#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <map>
#include <string>

#include "core/ports/IStore.h"

namespace CE::Adapters
{
    /// IStore on SPIFFS (the old store: today it is only read once, to move its values to NvsStore): all values live in memory and in one small JSON file (/store.json).
    /// SetI64 and SetString only stage a value in memory; Commit() writes the file once, and only if something changed.
    /// (Writing the file takes a while on SPIFFS, so it must not happen once per key.)
    /// Safe to call from several tasks.
    class SpiffsStore final : public Core::IStore
    {
    public:
        SpiffsStore();
        ~SpiffsStore() override;

        SpiffsStore(const SpiffsStore&) = delete;
        SpiffsStore& operator=(const SpiffsStore&) = delete;

        /// Mounts SPIFFS (formatting it on first use) and loads the stored values.
        /// A missing or unreadable file is not an error (starts empty). Returns false if the mount fails.
        /// With `formatIfFailed` false a partition that cannot be mounted is left alone (nothing to read, nothing formatted).
        [[nodiscard]] bool Begin(bool formatIfFailed = true);

        /// Writes every value and text loaded or staged into `target` (staged, not committed).
        void CopyTo(Core::IStore& target) const;

        bool GetI64(const char* key, int64_t& value) const override;
        bool SetI64(const char* key, int64_t value) override;
        bool GetString(const char* key, std::string& value) const override;
        bool SetString(const char* key, const std::string& value) override;
        bool Commit() override;

    private:
        bool Flush();  // caller holds the lock

        static constexpr const char* kFile = "/store.json";
        static constexpr const char* kTempFile = "/store.tmp";

        mutable SemaphoreHandle_t _mutex;
        std::map<std::string, int64_t> _values;     // what readers see (includes staged values)
        std::map<std::string, int64_t> _committed;  // what is in the file
        std::map<std::string, std::string> _texts;
        std::map<std::string, std::string> _committedTexts;
    };
}
