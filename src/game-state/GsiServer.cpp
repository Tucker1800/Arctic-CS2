#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <objbase.h>
#include "src/game-state/GsiServer.hpp"
#include "src/game-state/GsiConfig.hpp"
#include "src/settings/AppConfig.hpp"
#include <fstream>
#include <algorithm>
#include <cctype>
#include <limits>
#include <iterator>
namespace {
struct Socket { SOCKET value=INVALID_SOCKET; ~Socket(){if(value!=INVALID_SOCKET) closesocket(value);} };
std::string GetToken() {
    const auto dir=ConfigDirectory(); std::filesystem::create_directories(dir);
    const auto file=dir/gsi_config::TokenFilename;
    std::ifstream input(file); std::string token; input>>token;
    if(token.size()==32 && token.find_first_not_of("0123456789abcdef")==std::string::npos) return token;
    GUID id{}; if(FAILED(CoCreateGuid(&id))) throw std::runtime_error("Token creation failed");
    const auto* bytes=reinterpret_cast<const unsigned char*>(&id);
    const char* hex="0123456789abcdef"; token.clear();
    for(size_t i=0;i<sizeof(id);++i) {token+=hex[bytes[i]>>4];token+=hex[bytes[i]&15];}
    std::ofstream out(file,std::ios::trunc); out<<token; out.flush();
    if(!out) throw std::runtime_error("Token write failed"); return token;
}
// A single bounded Content-Length POST. No chunked bodies or persistent connections.
// Socket receive timeout and whole-request deadline prevent stalled clients blocking shutdown.
bool Receive(SOCKET client,std::string& body,std::atomic<bool>& stop) {
    std::string data; size_t end=std::string::npos,length=0;
    auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(!stop && std::chrono::steady_clock::now()<deadline) {
        char buffer[4096]; int n=recv(client,buffer,sizeof(buffer),0);
        if(n<=0) return false; data.append(buffer,n);
        if(end==std::string::npos) {
            auto pos=data.find("\r\n\r\n");
            if(pos==std::string::npos) {if(data.size()>8192) return false; continue;}
            if(pos>8192) return false;
            if(data.rfind("POST / HTTP/1.1\r\n",0)!=0 && data.rfind("POST / HTTP/1.0\r\n",0)!=0) return false;
            std::string head=data.substr(0,pos+2);
            std::transform(head.begin(),head.end(),head.begin(),[](unsigned char c){return char(std::tolower(c));});
            if(head.find("\r\ntransfer-encoding:")!=std::string::npos) return false;
            auto field=head.find("\r\ncontent-length:");
            if(field==std::string::npos || head.find("\r\ncontent-length:",field+1)!=std::string::npos) return false;
            auto begin=field+17; auto last=head.find("\r\n",begin);
            auto value=head.substr(begin,last-begin);
            auto first=value.find_first_not_of(" \t"); auto final=value.find_last_not_of(" \t");
            if(first==std::string::npos) return false;
            value=value.substr(first,final-first+1);
            if(value.size()>6 || value.find_first_not_of("0123456789")!=std::string::npos) return false;
            length=std::stoul(value); if(!length || length>262144) return false;
            end=pos+4;
        }
        if(data.size()>end+length) return false;
        if(data.size()==end+length) {body=data.substr(end,length); return true;}
    }
    return false;
}
void Reply(SOCKET socket,bool ok) {
    const std::string response=ok ? "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n" :
        "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    size_t sent=0;
    while(sent<response.size()) {
        int n=send(socket,response.data()+sent,static_cast<int>(response.size()-sent),0);
        if(n<=0) break; sent+=n;
    }
}
}
GsiServer& Gsi(){static GsiServer server;return server;}
GsiServer::~GsiServer(){Stop();}
void GsiServer::Start(){
    if(worker.joinable()) return;
    try {token=GetToken(); stopping=false; accepted=0;rejected=0;receiveFailed=0;worker=std::thread(&GsiServer::Run,this);}
    catch(const std::exception& e){std::lock_guard<std::mutex> guard(mutex);state.status=e.what();}
}
void GsiServer::Stop(){stopping=true;if(worker.joinable()) worker.join();}
GsiDiagnostics GsiServer::Diagnostics() const {
    return {accepted.load(std::memory_order_relaxed),rejected.load(std::memory_order_relaxed),
        receiveFailed.load(std::memory_order_relaxed)};
}
GameState GsiServer::Snapshot(){
    std::lock_guard<std::mutex> guard(mutex); auto result=state;
    if(result.received!=std::chrono::steady_clock::time_point{} &&
       std::chrono::steady_clock::now()-result.received>std::chrono::seconds(15)) {
        result.status="GSI stale - waiting for update";result.health=result.armour=-1;
        result.player=result.map=result.phase="Unavailable";
    }
    return result;
}
void GsiServer::Run(){
    WSADATA ws{};
    if(WSAStartup(MAKEWORD(2,2),&ws)!=0){std::lock_guard<std::mutex> guard(mutex);state.status="Winsock startup failed";return;}
    while(!stopping) {
        Socket listener;listener.value=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        BOOL exclusive=TRUE; setsockopt(listener.value,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive));
        sockaddr_in address{};address.sin_family=AF_INET;address.sin_port=htons(3000);address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        if(listener.value==INVALID_SOCKET || bind(listener.value,reinterpret_cast<sockaddr*>(&address),sizeof(address))==SOCKET_ERROR || listen(listener.value,4)==SOCKET_ERROR) {
            {std::lock_guard<std::mutex> guard(mutex);state.status="GSI port 3000 unavailable (error "+std::to_string(WSAGetLastError())+"); retrying";}
            // Reimports can encounter closing sockets from the previous instance.
            // Keep exclusive ownership; retry without blocking rendering or shutdown.
            for(int i=0;i<20 && !stopping;++i)std::this_thread::sleep_for(std::chrono::milliseconds(100));
        } else {
            {std::lock_guard<std::mutex> guard(mutex);state.status="GSI listening - waiting for authenticated game data";}
            while(!stopping) {
                fd_set read;FD_ZERO(&read);FD_SET(listener.value,&read);timeval timeout{0,100000};
                int ready=select(0,&read,nullptr,nullptr,&timeout);if(ready==0) continue;
                if(ready==SOCKET_ERROR) break;
                Socket client;client.value=accept(listener.value,nullptr,nullptr);if(client.value==INVALID_SOCKET) continue;
                DWORD ms=250;setsockopt(client.value,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&ms),sizeof(ms));
                setsockopt(client.value,SOL_SOCKET,SO_SNDTIMEO,reinterpret_cast<const char*>(&ms),sizeof(ms));
                std::string body;GameState decoded;
                const bool received=Receive(client.value,body,stopping);
                bool ok=received && DecodeGameState(body,token,decoded);
                if(ok){++accepted;std::lock_guard<std::mutex> guard(mutex);state=std::move(decoded);}
                else if(received) ++rejected;
                else ++receiveFailed;
                Reply(client.value,ok);
            }
        }
    }
    WSACleanup();
}
bool GsiServer::ExportConfig(){
    try {
        if(token.empty()) throw std::runtime_error("GSI token unavailable");
        const auto writeConfig=[&](const std::filesystem::path& file) {
            // Never overwrite another integration using our stable basename.
            if(std::filesystem::exists(file) && !gsi_config::ArcticConfig(file)) return false;
            auto temporary=file;temporary+=L".tmp";
            std::ofstream out(temporary,std::ios::trunc);
            if(!out) return false;
            out<<gsi_config::Text(token);
            out.close();
            if(!out || !MoveFileExW(temporary.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return false;
            gsi_config::ArchiveLegacy(file.parent_path());
            return true;
        };

        wchar_t exe[32768]{};
        const DWORD length=GetModuleFileNameW(nullptr,exe,32768);
        bool savedInGame=false;
        if(length && length<32768) {
            const auto root=std::filesystem::path(exe).parent_path().parent_path().parent_path();
            savedInGame=writeConfig(root/L"csgo"/L"cfg"/gsi_config::Filename);
        }
        if(!savedInGame) {
            const auto dir=ConfigDirectory();
            std::filesystem::create_directories(dir);
            if(!writeConfig(dir/gsi_config::Filename)) throw std::runtime_error("Export write failed");
        }
        std::lock_guard<std::mutex> guard(mutex);
        exportStatus=savedInGame ? "Saved in csgo/cfg" : "Saved in %LOCALAPPDATA%/ArcticCS2";
        return true;
    }catch(const std::exception& e){std::lock_guard<std::mutex> guard(mutex);exportStatus=e.what();return false;}
}
std::string GsiServer::ExportStatus(){std::lock_guard<std::mutex> guard(mutex);return exportStatus;}
