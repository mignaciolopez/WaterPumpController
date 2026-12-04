#include "adapters/storage/NvsStore.h"

#include <nvs.h>
#include <nvs_flash.h>

#include "adapters/storage/SpiffsStore.h"
#include "core/StoreKey.h"

namespace CE::Adapters
{
    namespace
    {
        constexpr const char* kNamespace = "wpc";
        constexpr const char* kMovedKey = "store.v";   // 1 = the old SPIFFS store has been read (whether or not it had anything)

        class Lock
        {
        public:
            explicit Lock(const SemaphoreHandle_t mutex) : _mutex(mutex) { xSemaphoreTake(_mutex, portMAX_DELAY); }
            ~Lock() { xSemaphoreGive(_mutex); }
            Lock(const Lock&) = delete;
            Lock& operator=(const Lock&) = delete;

        private:
            SemaphoreHandle_t _mutex;
        };
    }

    NvsStore::NvsStore() : _mutex(xSemaphoreCreateMutex())
    {
    }

    NvsStore::~NvsStore()
    {
        if (_handle != 0) nvs_close(_handle);
        vSemaphoreDelete(_mutex);
    }

    bool NvsStore::Begin()
    {
        // The Arduino core and the WiFi library initialise NVS as well: doing it again is harmless.
        esp_err_t error = nvs_flash_init();
        if (error == ESP_ERR_NVS_NO_FREE_PAGES || error == ESP_ERR_NVS_NEW_VERSION_FOUND)
        {
            if (nvs_flash_erase() != ESP_OK) return false;
            error = nvs_flash_init();
        }
        if (error != ESP_OK) return false;

        nvs_handle_t handle = 0;
        if (nvs_open(kNamespace, NVS_READWRITE, &handle) != ESP_OK) return false;

        {
            Lock lock(_mutex);
            _handle = handle;
            _stagedValues.clear();
            _stagedTexts.clear();
        }

        int64_t moved = 0;
        if (!GetI64(kMovedKey, moved) || moved != 1) MoveFromSpiffs();
        return true;
    }

    // What the SPIFFS store held (the settings, the pump's state, the login, the WiFi, the sensor node's copy) is copied into NVS, once.
    // The old file stays where it is: a firmware rolled back to an older version still finds its settings (as they were).
    void NvsStore::MoveFromSpiffs()
    {
        {
            SpiffsStore old;
            if (old.Begin(false)) old.CopyTo(*this);   // no mount: nothing was ever saved there (and nothing is formatted)
        }

        (void)SetI64(kMovedKey, 1);
        (void)Commit();                                // a failure leaves the mark unset: the move is tried again at the next start
    }

    bool NvsStore::GetI64(const char* key, int64_t& value) const
    {
        Lock lock(_mutex);

        const auto staged = _stagedValues.find(key);
        if (staged != _stagedValues.end())
        {
            value = staged->second;
            return true;
        }

        if (_handle == 0) return false;
        int64_t stored = 0;
        if (nvs_get_i64(_handle, Core::NvsKey(key).c_str(), &stored) != ESP_OK) return false;

        value = stored;
        return true;
    }

    bool NvsStore::SetI64(const char* key, const int64_t value)
    {
        Lock lock(_mutex);

        _stagedValues[key] = value;   // Commit() writes it
        return true;
    }

    bool NvsStore::GetString(const char* key, std::string& value) const
    {
        Lock lock(_mutex);

        const auto staged = _stagedTexts.find(key);
        if (staged != _stagedTexts.end())
        {
            value = staged->second;
            return true;
        }

        if (_handle == 0) return false;
        const std::string shortKey = Core::NvsKey(key);
        size_t size = 0;
        if (nvs_get_str(_handle, shortKey.c_str(), nullptr, &size) != ESP_OK || size == 0) return false;

        std::string text(size, '\0');
        if (nvs_get_str(_handle, shortKey.c_str(), text.data(), &size) != ESP_OK) return false;

        text.resize(size - 1);        // without the terminating NUL
        value = std::move(text);
        return true;
    }

    bool NvsStore::SetString(const char* key, const std::string& value)
    {
        Lock lock(_mutex);

        _stagedTexts[key] = value;    // Commit() writes it
        return true;
    }

    bool NvsStore::Commit()
    {
        Lock lock(_mutex);
        return CommitLocked();
    }

    bool NvsStore::CommitLocked()
    {
        if (_handle == 0)
        {
            _stagedValues.clear();
            _stagedTexts.clear();
            return false;
        }

        bool ok = true;

        for (const auto& [key, value] : _stagedValues)
        {
            const std::string shortKey = Core::NvsKey(key.c_str());
            int64_t stored = 0;
            if (nvs_get_i64(_handle, shortKey.c_str(), &stored) == ESP_OK && stored == value) continue;   // already there: no flash write
            if (nvs_set_i64(_handle, shortKey.c_str(), value) != ESP_OK) { ok = false; break; }
        }

        if (ok)
        {
            for (const auto& [key, value] : _stagedTexts)
            {
                const std::string shortKey = Core::NvsKey(key.c_str());
                std::string stored;
                size_t size = 0;
                if (nvs_get_str(_handle, shortKey.c_str(), nullptr, &size) == ESP_OK && size == value.size() + 1)
                {
                    stored.resize(size);
                    if (nvs_get_str(_handle, shortKey.c_str(), stored.data(), &size) == ESP_OK && std::string(stored.c_str()) == value) continue;
                }
                if (nvs_set_str(_handle, shortKey.c_str(), value.c_str()) != ESP_OK) { ok = false; break; }
            }
        }

        if (ok) ok = nvs_commit(_handle) == ESP_OK;

        _stagedValues.clear();        // written, or dropped: the caller is told which
        _stagedTexts.clear();
        return ok;
    }
}
