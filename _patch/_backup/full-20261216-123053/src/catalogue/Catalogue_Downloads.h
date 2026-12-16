#pragma once
// Windows-only background thumbnail downloads. No GPU calls on the worker.
#include <winhttp.h>
#include <shlobj.h>
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>
#pragma comment(lib, "winhttp.lib")

// Cache for downloading and storing images from the Steam community CDN. The cache is stored in the LocalAppData\Arctic\catalogue-cache directory. The cache uses a FNV-1a hash of the URL to generate a unique filename for each image. The cache will not attempt to download the same URL more than once per minute. The cache will reject empty or invalid images, and will only accept PNG or JPEG images. The cache will not exceed 8 MB per image.
namespace catalogue_downloads {
class Cache {
    struct Internet {
        HINTERNET handle;
        explicit Internet(HINTERNET h) : handle(h) {}
        ~Internet() { if(handle) WinHttpCloseHandle(handle); }
        operator HINTERNET() const { return handle; }
    };
    std::filesystem::path directory;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::string> queue;
    std::map<std::string, std::chrono::steady_clock::time_point> attempted;
    std::atomic<bool> stopping{false};
    std::thread worker;
    // Restrict network image loading to the existing Steam inventory CDN and
    // Steam avatar CDNs. Arbitrary URLs from provider JSON are never fetched.
    static bool allowed(const std::string& url) {
        return url.rfind("https://community.akamai.steamstatic.com/economy/image/", 0) == 0 ||
            url.rfind("https://avatars.steamstatic.com/", 0) == 0 ||
            url.rfind("https://avatars.fastly.steamstatic.com/", 0) == 0 ||
            url.rfind("https://steamcdn-a.akamaihd.net/", 0) == 0 ||
            url.rfind("https://community.cloudflare.steamstatic.com/", 0) == 0 ||
            url.rfind("https://avatars.akamai.steamstatic.com/", 0) == 0;
    }
    std::filesystem::path filename(const std::string& url) const {
        uint64_t hash=14695981039346656037ull;
        for(unsigned char c:url) hash=(hash^c)*1099511628211ull;
        char name[32]; std::snprintf(name,sizeof(name),"%016llx.image",
            static_cast<unsigned long long>(hash));
        return directory / name;
    }
    // Fetches the image from the given URL and saves it to the cache directory. Returns true if the image was successfully downloaded and saved, false otherwise. The function will reject empty or invalid images, and will only accept PNG or JPEG images. The function will not attempt to download the same URL more than once per minute.
    bool fetch(const std::string& url) {
        if (!allowed(url)) return false;
        const std::size_t hostStart = std::string("https://").size();
        const std::size_t hostEnd = url.find('/', hostStart);
        if (hostEnd == std::string::npos) return false;
        const std::wstring host(url.begin()+hostStart, url.begin()+hostEnd);
        const std::wstring object(url.begin()+hostEnd, url.end());
        Internet session(WinHttpOpen(L"ArcticCatalogue/1.0",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
        if(!session.handle) return false;
        WinHttpSetTimeouts(session,4000,4000,4000,4000);
        Internet connection(WinHttpConnect(session,host.c_str(),INTERNET_DEFAULT_HTTPS_PORT,0));
        if(!connection.handle) return false;
        Internet request(WinHttpOpenRequest(connection,L"GET",object.c_str(),nullptr,
            WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
        if(!request.handle) return false;
        DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(request,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect));
        if(stopping || !WinHttpSendRequest(request,WINHTTP_NO_ADDITIONAL_HEADERS,0,
            WINHTTP_NO_REQUEST_DATA,0,0,0) || !WinHttpReceiveResponse(request,nullptr)) return false;
        DWORD status=0,size=sizeof(status);
        if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX) || status!=200) return false;
        std::vector<unsigned char> bytes;
        unsigned char block[16384];
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
        while(!stopping && std::chrono::steady_clock::now()<deadline) {
            DWORD count=0;
            if(!WinHttpReadData(request,block,sizeof(block),&count)) return false;
            if(!count) {
                // Reject empty/error documents; WIC performs full image decoding later.
                const bool png=bytes.size()>8 && bytes[0]==137 && bytes[1]=='P' && bytes[2]=='N' && bytes[3]=='G';
                const bool jpeg=bytes.size()>3 && bytes[0]==255 && bytes[1]==216 && bytes[2]==255;
                if(!png && !jpeg) return false;
                const auto target=filename(url);
                auto temporary=target; temporary += L".part";
                std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
                out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
                out.close();
                std::error_code ec;
                if(!out) { std::filesystem::remove(temporary,ec); return false; }
                std::filesystem::rename(temporary,target,ec);
                if(ec) {std::filesystem::remove(temporary,ec);return false;}
                return true;
            }
            if(bytes.size()+count>8*1024*1024) return false;
            bytes.insert(bytes.end(),block,block+count);
        }
        return false;
    }
    // The worker thread function that processes the download queue. It waits for new URLs to be added to the queue, fetches them, and updates the attempted map with the time of the last attempt. The function will exit when stopping is set to true.
    void run() {
        for(;;) {
            std::string url;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock,[&]{return stopping || !queue.empty();});
                if(stopping) return;
                url=std::move(queue.front());queue.pop_front();
            }
            fetch(url);
            std::lock_guard<std::mutex> lock(mutex);
            attempted[url]=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        }
    }
public:
    ~Cache(){stop();}
    void start() {
        stop();
        PWSTR local=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) return;
        directory=std::filesystem::path(local)/L"Arctic"/L"catalogue-cache";
        CoTaskMemFree(local);
        std::error_code ec; std::filesystem::create_directories(directory,ec);
        if(ec) {directory.clear();return;}
        stopping=false; worker=std::thread([this]{ try { run(); } catch(...) {} });
    }
    std::wstring resolve(const std::string& url) {
        if(directory.empty() || !allowed(url)) return {};
        const auto path=filename(url);
        std::error_code ec;
        if(std::filesystem::is_regular_file(path,ec)) return path.wstring();
        std::lock_guard<std::mutex> lock(mutex);
        auto it=attempted.find(url);
        if(queue.size()<256 && (it==attempted.end() || it->second<std::chrono::steady_clock::now())) {
            attempted[url]=std::chrono::steady_clock::time_point::max();
            queue.push_back(url); wake.notify_one();
        }
        return {};
    }
    void stop() {
        stopping=true; wake.notify_all();
        if(worker.joinable()) worker.join();
        queue.clear();attempted.clear();directory.clear();
    }
};
}
