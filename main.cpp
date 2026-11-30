#include <iostream>
#include "json.hpp"
#include "httplib.h"

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

using json = nlohmann::json;

#ifndef PUBLIC_DIR
#define PUBLIC_DIR "./public"
#endif

static std::atomic<int> g_seq{0};

json make_snapshot()
{
    const auto now = std::chrono::system_clock::now();
    const auto ts = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();

    return {
        {"seq", ++g_seq},
        {"timestamp", ts},
        {"status", "OK"},
        {"items", json::array({
         {{"id", 1}, {"name", "alpha"}},
         {{"id", 2}, {"name", "beta"}},
         {{"id", 3}, {"name", "gamma"}},
        })}
    };
}

void setup_routes(httplib::Server &server)
{
    if (!server.set_mount_point("/", PUBLIC_DIR "/"))
    {
        std::cerr << "Failed to set up mount_point " << PUBLIC_DIR << "/" << std::endl;
    }

    server.Get("/api/snapshot", [](const httplib::Request&, httplib::Response& res)
    {
        res.set_content(make_snapshot().dump(), "application/json");
    });
}

void print_version()
{
    // cpp-httplib version (string macro defined in httplib.h
    std::cout << "cpp-httplib   : "<< CPPHTTPLIB_VERSION << std::endl;

    // nlohmann/json version
    std::cout << "nlohmann/json : " << NLOHMANN_JSON_VERSION_MAJOR << "."
                                    << NLOHMANN_JSON_VERSION_MINOR << "."
                                    << NLOHMANN_JSON_VERSION_PATCH << std::endl;
}

int run_self_test()
{
    httplib::Server server;
    setup_routes(server);

    const int port = server.bind_to_any_port("127.0.0.1");
    if (port < 0)
    {
        std::cerr << "Failed to bind to port " << port << std::endl;
        return 1;
    }

    std::thread server_thread([&](){server.listen_after_bind();});
    server.wait_until_ready();
    std::cout << "Server listening on 127.0.0.1: port " << port << std::endl;

    httplib::Client cli("127.0.0.1", port);
    cli.set_connection_timeout(std::chrono::milliseconds(2000));
    cli.set_read_timeout(std::chrono::milliseconds(2000));

    int failures = 0;
    auto check = [&](bool ok, const std::string& name) {
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << '\n';
        if (!ok) ++failures;
    };

    // 1) API returns 200 + valid JSON with expected fields
    json first;
    {
        auto res = cli.Get("/api/snapshot");
        const bool got = static_cast<bool>(res) && res->status == 200;
        check(got, "GET /api/snapshot -> 200");
        if (got) {
            first = json::parse(res->body, nullptr, false);
            check(!first.is_discarded(), "response body is valid JSON");
            check(first.value("status", "") == "ok", "status == \"ok\"");
            check(first.contains("items") && first["items"].size() == 3,
                  "items has 3 entries");
            std::cout << "       body: " << res->body << '\n';
        }
    }

    // 2) Second call gives a fresh snapshot (seq increments)
    {
        auto res = cli.Get("/api/snapshot");
        bool ok = false;
        if (res && res->status == 200) {
            json second = json::parse(res->body, nullptr, false);
            ok = !second.is_discarded() && !first.is_discarded() &&
                 second.value("seq", 0) > first.value("seq", 0);
        }
        check(ok, "second snapshot has higher seq");
    }

    // 3) Static file is served
    {
        auto res = cli.Get("/");
        check(res && res->status == 200 &&
                  res->body.find("version_check") != std::string::npos,
              "GET / serves public/index.html");
    }

    // 4) Unknown path -> 404
    {
        auto res = cli.Get("/nope");
        check(res && res->status == 404, "GET /nope -> 404");
    }

    server.stop();
    server_thread.join();

    std::cout << '\n' << (failures == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED")
              << '\n';
    return failures == 0 ? 0 : 1;

}

int run_server(int port)
{
    httplib::Server server;
    setup_routes(server);
    std::cout << "serving on http://127.0.0.1:" << port
              << "  (Ctrl+C to stop)\n"
              << "  /              static page\n"
              << "  /api/snapshot  JSON snapshot\n";
    if (!server.listen("127.0.0.1", port))
    {
        std::cerr << "Failed to listen to port " << port << std::endl;
        return 1;
    }
    return 0;
}

int main(int argc, char** argv)
{
    std::cout << "Http & Json with Third-party libraries!" << std::endl;
    print_version();

    if (argc >= 2 && std::string(argv[1]) == "--serve") {
        const int port = (argc >= 3) ? std::atoi(argv[2]) : 8080;
        return run_server(port);
    }
    return run_self_test();

    return 0;
}
