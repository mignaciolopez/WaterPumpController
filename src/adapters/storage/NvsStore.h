#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <cstdint>
#include <map>
#include <string>

#include "core/ports/IStore.h"

namespace CE::Adapters
{
    /// IStore on the ESP32's NVS (the flash's key/value partition, which the partition table already has): no file system, and a write is
    /// one small flash entry instead of rewriting a whole file. SetI64 and SetString stage a value in memory; Commit() writes what
    /// changed, and only that (an equal value is not written again: flash wears).
    /// Keys longer than 15 characters are shortened by Core::NvsKey. A power loss in the middle of a Commit() can leave some of its
    /// keys written and some not (a file replaced as a whole could not): each key is written whole.
    /// Safe to call from several tasks.
    class NvsStore final : public Core::IStore
    {
    public:
        NvsStore();
        ~NvsStore() override;

        NvsStore(const NvsStore&) = delete;
        NvsStore& operator=(const NvsStore&) = delete;

        /// Opens NVS. The first time (nothing is marked as moved yet) it also moves what the old SPIFFS store held, once. Returns false
        /// if NVS cannot be opened.
        [[nodiscard]] bool Begin();

        bool GetI64(const char* key, int64_t& value) const override;
        bool SetI64(const char* key, int64_t value) override;
        bool GetString(const char* key, std::string& value) const override;
        bool SetString(const char* key, const std::string& value) override;
        bool Commit() override;

    private:
        bool CommitLocked();              // the caller holds the lock
        void MoveFromSpiffs();            // once: copies the old store's values, then marks it done

        mutable SemaphoreHandle_t _mutex;
        uint32_t _handle = 0;             // the open NVS namespace (0 = not open)
        std::map<std::string, int64_t> _stagedValues;
        std::map<std::string, std::string> _stagedTexts;
    };
}
