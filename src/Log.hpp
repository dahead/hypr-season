#pragma once
//
// NDJSON logger to stderr + ~/.cache/hypr-season.log.
// One JSON object per line: {"ts":<ms>,"plugin":"hypr-season","level":...,"event":...,"detail":...}
//

#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>

namespace season::log {

    enum class ELevel { Debug, Info, Warn, Error };

    using Field   = std::variant<std::string, double, long long, bool>;
    using Fields  = std::initializer_list<std::pair<std::string_view, Field>>;

    void open();
    void close();

    void write(ELevel lvl, std::string_view event, Fields f = {});

    inline void debug(std::string_view event, Fields f = {}) { write(ELevel::Debug, event, f); }
    inline void info (std::string_view event, Fields f = {}) { write(ELevel::Info,  event, f); }
    inline void warn (std::string_view event, Fields f = {}) { write(ELevel::Warn,  event, f); }
    inline void error(std::string_view event, Fields f = {}) { write(ELevel::Error, event, f); }

}
