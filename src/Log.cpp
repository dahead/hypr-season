#include "Log.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <string>

namespace season::log {

    namespace {
        std::FILE* g_file = nullptr;
        std::mutex g_mutex;

        const char* levelStr(ELevel l) {
            switch (l) {
                case ELevel::Debug: return "debug";
                case ELevel::Info:  return "info";
                case ELevel::Warn:  return "warn";
                case ELevel::Error: return "error";
            }
            return "info";
        }

        long long nowMs() {
            using namespace std::chrono;
            return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        }

        std::string escape(std::string_view s) {
            std::string out;
            out.reserve(s.size() + 4);
            for (char c : s) {
                switch (c) {
                    case '"':  out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\n': out += "\\n";  break;
                    case '\r': out += "\\r";  break;
                    case '\t': out += "\\t";  break;
                    default:
                        if (static_cast<unsigned char>(c) < 0x20) {
                            char buf[8];
                            std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                            out += buf;
                        } else {
                            out += c;
                        }
                }
            }
            return out;
        }

        void appendField(std::string& out, std::string_view key, const Field& v) {
            out += '"';
            out += escape(key);
            out += "\":";
            if (auto* s = std::get_if<std::string>(&v)) {
                out += '"';
                out += escape(*s);
                out += '"';
            } else if (auto* d = std::get_if<double>(&v)) {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%.6g", *d);
                out += buf;
            } else if (auto* i = std::get_if<long long>(&v)) {
                out += std::to_string(*i);
            } else if (auto* b = std::get_if<bool>(&v)) {
                out += (*b ? "true" : "false");
            }
        }
    }

    void open() {
        std::lock_guard lk{g_mutex};
        if (g_file) return;

        const char* home = std::getenv("HOME");
        if (!home) home = "/tmp";

        std::filesystem::path dir = std::filesystem::path(home) / ".cache";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);

        std::filesystem::path path = dir / "hypr-season.log";
        g_file = std::fopen(path.c_str(), "ae");
    }

    void close() {
        std::lock_guard lk{g_mutex};
        if (g_file) {
            std::fclose(g_file);
            g_file = nullptr;
        }
    }

    void write(ELevel lvl, std::string_view event, Fields f) {
        std::string line;
        line.reserve(96 + event.size());
        line += '{';
        line += "\"ts\":";
        line += std::to_string(nowMs());
        line += ",\"plugin\":\"hypr-season\",\"level\":\"";
        line += levelStr(lvl);
        line += "\",\"event\":\"";
        line += escape(event);
        line += '"';
        if (f.size() > 0) {
            line += ",\"detail\":{";
            bool first = true;
            for (auto& [k, v] : f) {
                if (!first) line += ',';
                first = false;
                appendField(line, k, v);
            }
            line += '}';
        }
        line += "}\n";

        std::lock_guard lk{g_mutex};
        std::fputs(line.c_str(), stderr);
        if (g_file) {
            std::fputs(line.c_str(), g_file);
            std::fflush(g_file);
        }
    }

}
