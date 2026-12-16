#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace steam {

class http {
  public:
    static bool initialize(); // resolves steam_api64.dll + pipe
    static bool ready();

    static std::uint32_t create_get(const char* url);
    static std::uint32_t create_post(const char* url, const char* content_type, const void* body,
                                     std::uint32_t body_size);

    static bool set_header(std::uint32_t req, const char* name, const char* value);
    static bool set_timeout(std::uint32_t req, std::uint32_t seconds);

    static bool send(std::uint32_t req, std::uint64_t* out_call);
    static bool send_and_wait(std::uint32_t req, std::uint32_t timeout_ms);
    static bool send_and_forget(std::uint32_t req);

    static bool get_response_body(std::uint32_t req, std::vector<std::uint8_t>& out_data);
    static bool get_response_text(std::uint32_t req, std::string& out_text);
    static bool get_response_header(std::uint32_t req, const char* name, std::string& out_value);

    static void release(std::uint32_t req);

    // convenience: create -> send -> wait -> read -> release, all in one call
    static bool fetch_text(const char* url, std::string& out_text, std::uint32_t timeout_ms = 8000);

    // writes ok/len/head to %TEMP%\arctic_steam.log using per-call fopen/fprintf/fclose
    static void self_test(const char* url);
};

class friends {
  public:
    static bool initialize();
    static int get_medium_friend_avatar(std::uint64_t steam_id);
    static int get_small_friend_avatar(std::uint64_t steam_id);
    static std::string get_persona_name();
    static std::string get_friend_persona_name(std::uint64_t steam_id);
};

class user {
  public:
    static bool initialize();
    static std::uint64_t get_steam_id();
    static bool is_logged_on();
};

class utils {
  public:
    static bool initialize();
    static bool get_image_size(int image, std::uint32_t* width, std::uint32_t* height);
    static bool get_image_rgba(int image, std::uint8_t* dest, int dest_size);
    static std::uint32_t get_app_id();
    static std::uint32_t get_server_real_time();
};

class avatar {
  public:
    // friends::get_medium_friend_avatar -> utils::get_image_size/rgba, cached per steam id
    static bool load(std::uint64_t steam_id, std::uint32_t& width, std::uint32_t& height,
                     std::vector<std::uint8_t>& rgba);
};

} // namespace steam
