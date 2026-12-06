#include "adapters/codec/OpenApi.h"

#include <ArduinoJson.h>

#include "adapters/codec/CodecCommon.h"
#include "core/Messages.h"
#include "core/Settings.h"

namespace CE::Adapters::OpenApi
{
    using namespace Core;

    namespace
    {
        constexpr const char* kJson = "application/json";

        void SchemaRef(const JsonObject target, const char* name)
        {
            target["$ref"] = std::string("#/components/schemas/") + name;  // copied: the string is temporary
        }

        // A response whose body is a component schema.
        void JsonResponse(const JsonObject responses, const char* status, const char* description, const char* schema)
        {
            const JsonObject response = responses[status].to<JsonObject>();
            response["description"] = description;
            SchemaRef(response["content"][kJson]["schema"].to<JsonObject>(), schema);
        }

        void Property(const JsonObject properties, const char* name, const char* type, const char* description)
        {
            const JsonObject property = properties[name].to<JsonObject>();
            property["type"] = type;
            property["description"] = description;
        }

        void NullableNumber(const JsonObject properties, const char* name, const char* description)
        {
            const JsonObject property = properties[name].to<JsonObject>();
            property["type"] = "number";
            property["nullable"] = true;
            property["description"] = description;
        }

        void Required(const JsonObject schema, std::initializer_list<const char*> names)
        {
            const JsonArray required = schema["required"].to<JsonArray>();
            for (const char* name : names) required.add(name);
        }

        void RequestBody(const JsonObject operation, const char* schema, const char* description)
        {
            const JsonObject body = operation["requestBody"].to<JsonObject>();
            body["required"] = true;
            body["description"] = description;
            SchemaRef(body["content"][kJson]["schema"].to<JsonObject>(), schema);
        }

        // ---------------------------------------------------------------- paths

        void BuildPaths(const JsonObject paths)
        {
            {
                const JsonObject get = paths["/state"]["get"].to<JsonObject>();
                get["operationId"] = "getState";
                get["tags"].add("state");
                get["summary"] = "Pump state, water level, sensor range and weather";
                get["description"] = "Answered from a copy refreshed whenever something changes (at most 250 ms old).";
                const JsonObject parameter = get["parameters"].add<JsonObject>();
                parameter["name"] = "active";
                parameter["in"] = "query";
                parameter["required"] = false;
                parameter["description"] = "A pump board asking a sensor node: seconds to read the sensors at the pump-on pace (max 300). 0 = the pump is off.";
                parameter["schema"]["type"] = "integer";
                JsonResponse(get["responses"].to<JsonObject>(), "200", "The current state", "State");
            }
            {
                const JsonObject get = paths["/settings"]["get"].to<JsonObject>();
                get["operationId"] = "getSettings";
                get["tags"].add("settings");
                get["summary"] = "All settings";
                JsonResponse(get["responses"].to<JsonObject>(), "200", "The current settings", "Settings");

                const JsonObject put = paths["/settings"]["put"].to<JsonObject>();
                put["operationId"] = "updateSettings";
                put["tags"].add("settings");
                put["summary"] = "Change one or more settings";
                put["description"] = "All values are applied together or not at all, and are saved in flash. Values must be "
                                     "integers.";
                RequestBody(put, "SettingsUpdate", "The settings to change");
                const JsonObject responses = put["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Applied and saved", "Ok");
                JsonResponse(responses, "400", "Malformed request: not a JSON object, body missing or too large (512 bytes), "
                                               "or an unknown setting (BAD_REQUEST, UNKNOWN_FIELD)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
                JsonResponse(responses, "422", "A value is not an integer, is out of range, or breaks "
                                               "criticalLevelCm < minLevelCm < heightCm (INVALID_VALUE)", "Error");
                JsonResponse(responses, "500", "Device error, queue full or no answer within 2 seconds (INTERNAL)", "Error");
            }
            {
                const JsonObject post = paths["/pump"]["post"].to<JsonObject>();
                post["operationId"] = "setPump";
                post["tags"].add("pump");
                post["summary"] = "Switch the pump on or off";
                post["description"] = "The pump's safety rules still apply: a start can be refused during a cooldown, too "
                                      "soon after a stop, when the tank is full or during a fault, and a stop is refused "
                                      "within the minimum run time.";
                RequestBody(post, "PumpCommand", "The wanted state");
                const JsonObject responses = post["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Done", "Ok");
                JsonResponse(responses, "400", "Malformed request (BAD_REQUEST)", "Error");
                JsonResponse(responses, "404", "The device has no pump (NOT_AVAILABLE)", "Error");
                JsonResponse(responses, "409", "The pump refused (PUMP_COOLDOWN, PUMP_TOO_SOON, HIGH_LEVEL, PUMP_FAULT)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
                JsonResponse(responses, "500", "Device error, queue full or no answer within 2 seconds (INTERNAL)", "Error");
            }
            {
                const JsonObject get = paths["/info"]["get"].to<JsonObject>();
                get["operationId"] = "getInfo";
                get["tags"].add("meta");
                get["summary"] = "The installed firmware and the device";
                get["description"] = "Version and build time of the firmware, the slot it runs from, whether an over-the-air "
                                     "update is still being tested, and uptime and memory. Read it after an update to see "
                                     "which firmware is running.";
                JsonResponse(get["responses"].to<JsonObject>(), "200", "Firmware and device information", "Info");
            }
            {
                const JsonObject post = paths["/firmware"]["post"].to<JsonObject>();
                post["operationId"] = "uploadFirmware";
                post["tags"].add("meta");
                post["summary"] = "Install a new firmware";
                post["description"] = "The body is the firmware file (the .bin the build produces) as raw bytes. The pump is switched off for 5 minutes, the file goes to the other flash slot and the device restarts into it, then tests it and goes back to the old one if the test fails: read /info for the outcome. No other request is answered while the file arrives.";
                const JsonObject body = post["requestBody"].to<JsonObject>();
                body["required"] = true;
                body["content"]["application/octet-stream"]["schema"]["type"] = "string";
                body["content"]["application/octet-stream"]["schema"]["format"] = "binary";
                const JsonObject responses = post["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Installed; the device restarts in about 2 seconds", "Ok");
                JsonResponse(responses, "400", "Not a firmware of this project, too small, or the upload stalled (BAD_REQUEST)", "Error");
                JsonResponse(responses, "409", "Another update is running (BAD_REQUEST)", "Error");
                JsonResponse(responses, "413", "Larger than the firmware slot (BAD_REQUEST)", "Error");
                JsonResponse(responses, "500", "The pump could not be switched off, or the flash write failed (INTERNAL)", "Error");
            }
            {
                const JsonObject post = paths["/pump/clear"]["post"].to<JsonObject>();
                post["operationId"] = "clearPumpFault";
                post["tags"].add("pump");
                post["summary"] = "Clear the PUMP_DRY fault";
                post["description"] = "A person has looked at the pump: ends the fault pumpDry (the water did not rise three times in a row after a start), which stays until this is called "
                                      "(it survives a restart). Answers ok also when there is nothing to clear. The body must be {}.";
                RequestBody(post, "Empty", "An empty JSON object");
                const JsonObject responses = post["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Done", "Ok");
                JsonResponse(responses, "400", "Malformed request (BAD_REQUEST, UNKNOWN_FIELD)", "Error");
                JsonResponse(responses, "404", "The device has no pump (NOT_AVAILABLE)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
            }
            {
                const JsonObject post = paths["/restart"]["post"].to<JsonObject>();
                post["operationId"] = "restart";
                post["tags"].add("meta");
                post["summary"] = "Restart the device";
                post["description"] = "Restarts the device about 1.5 seconds after the answer, like its reset button. The pump is off until it runs again; allow about half a minute. The body must be {}.";
                RequestBody(post, "Empty", "An empty JSON object");
                const JsonObject responses = post["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "It will restart in about 1.5 seconds", "Ok");
                JsonResponse(responses, "400", "Malformed request (BAD_REQUEST)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
            }
            {
                const JsonObject path = paths["/remote"].to<JsonObject>();
                const JsonObject get = path["get"].to<JsonObject>();
                get["operationId"] = "getRemote";
                get["tags"].add("meta");
                get["summary"] = "The link to the sensor node";
                get["description"] = "The address of the sensor node this device takes its sensor data from (empty: none), whether "
                                     "it answered within the timeout, and when it last did.";
                JsonResponse(get["responses"].to<JsonObject>(), "200", "The link to the sensor node", "Remote");

                const JsonObject put = path["put"].to<JsonObject>();
                put["operationId"] = "setRemote";
                put["tags"].add("meta");
                put["summary"] = "Set the sensor node";
                put["description"] = "Takes the level, weather and XKC states from the device at this IPv4 address or name (WaterTank.local); empty stops using one. Saved. While the node cannot be reached the pump is stopped and kept off. See features.remote in /info.";
                RequestBody(put, "RemoteRequest", "The address of the sensor node");
                const JsonObject responses = put["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Saved", "Ok");
                JsonResponse(responses, "400", "Malformed request (BAD_REQUEST, UNKNOWN_FIELD)", "Error");
                JsonResponse(responses, "404", "This device cannot take sensor data from a sensor node (NOT_AVAILABLE)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
                JsonResponse(responses, "422", "The address is not an IPv4 address or a valid name (INVALID_VALUE)", "Error");
                JsonResponse(responses, "500", "The address could not be saved (INTERNAL)", "Error");
            }
            {
                const JsonObject put = paths["/hostname"]["put"].to<JsonObject>();
                put["operationId"] = "setHostname";
                put["tags"].add("meta");
                put["summary"] = "Set the name on the network";
                put["description"] = "The name the device answers to as name.local. Saved now, used after the next restart (see hostnameNext in /info); empty goes back to the default (hostnameDefault).";
                RequestBody(put, "HostnameRequest", "The new name");
                const JsonObject responses = put["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Saved", "Ok");
                JsonResponse(responses, "400", "Malformed request (BAD_REQUEST, UNKNOWN_FIELD)", "Error");
                JsonResponse(responses, "404", "This device has no network name (NOT_AVAILABLE)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
                JsonResponse(responses, "422", "Not a valid name: 1 to 63 letters, digits or hyphens, not starting or ending with a hyphen (INVALID_VALUE)", "Error");
                JsonResponse(responses, "500", "It could not be saved (INTERNAL)", "Error");
            }
            {
                const JsonObject get = paths["/remote/settings"]["get"].to<JsonObject>();
                get["operationId"] = "getRemoteSettings";
                get["tags"].add("meta");
                get["summary"] = "The sensor node's settings";
                get["description"] = "The sensor settings of the sensor node as this device holds them (it read them at start, when the Settings page opened and "
                                     "when the node said they changed). refresh=1 reads them again now: the answer is what is held, and the event remote.settings "
                                     "follows when the new copy arrives.";
                const JsonObject parameter = get["parameters"].add<JsonObject>();
                parameter["name"] = "refresh";
                parameter["in"] = "query";
                parameter["required"] = false;
                parameter["schema"]["type"] = "integer";
                const JsonObject responses = get["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "The held copy", "RemoteSettings");
                JsonResponse(responses, "404", "This device cannot have a sensor node (NOT_AVAILABLE)", "Error");
            }
            {
                const JsonObject path = paths["/wifi"].to<JsonObject>();
                const JsonObject get = path["get"].to<JsonObject>();
                get["operationId"] = "getWifi";
                get["tags"].add("meta");
                get["summary"] = "The WiFi connection";
                get["description"] = "The network the device is set to join, whether it is connected, its address and signal. "
                                     "The password is never returned.";
                JsonResponse(get["responses"].to<JsonObject>(), "200", "The WiFi connection", "Wifi");

                const JsonObject put = path["put"].to<JsonObject>();
                put["operationId"] = "setWifi";
                put["tags"].add("meta");
                put["summary"] = "Join another WiFi network";
                put["description"] = "The device tries the new network for 30 seconds: if it connects the credentials are saved, if not it goes back to the previous network, so a typo cannot cut it off. The answer comes before the switch and the address may change. Read GET /wifi (lastChange) for the outcome.";
                RequestBody(put, "WifiRequest", "The network name and password");
                const JsonObject responses = put["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Accepted: the device is trying the network", "Ok");
                JsonResponse(responses, "400", "Malformed request (BAD_REQUEST, UNKNOWN_FIELD)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
                JsonResponse(responses, "422", "The name is empty or over 32 bytes, or the password is not empty and not 8 to 63 characters (INVALID_VALUE)", "Error");
                JsonResponse(responses, "500", "A change is already being tried (INTERNAL)", "Error");
            }
            {
                const JsonObject get = paths["/log"]["get"].to<JsonObject>();
                get["operationId"] = "getLog";
                get["tags"].add("meta");
                get["summary"] = "Recent log lines";
                get["description"] = "The last 150 log lines the device kept in memory. Ask again with after set to the next "
                                     "value of the previous answer to receive only new lines (the page does this every 2 seconds).";
                const JsonObject parameter = get["parameters"].add<JsonObject>();
                parameter["name"] = "after";
                parameter["in"] = "query";
                parameter["required"] = false;
                parameter["description"] = "Only lines with a higher number. 0 or missing: everything kept. At most 100 lines per answer.";
                parameter["schema"]["type"] = "integer";
                parameter["schema"]["minimum"] = 0;
                JsonResponse(get["responses"].to<JsonObject>(), "200", "Log lines, oldest first", "Log");
            }
            {
                const JsonObject get = paths["/openapi.json"]["get"].to<JsonObject>();
                get["operationId"] = "getOpenApiDocument";
                get["tags"].add("meta");
                get["summary"] = "This document";
                get["description"] = "Sent with Access-Control-Allow-Origin: * so that a web page on another site can read it.";
                const JsonObject ok = get["responses"]["200"].to<JsonObject>();
                ok["description"] = "The OpenAPI document";
                ok["content"][kJson]["schema"]["type"] = "object";
            }
        }

        // The operations that need a login: they can answer 401 and say which scheme they use.
        void RequireLogin(const JsonObject paths, const char* path, const char* method)
        {
            const JsonObject operation = paths[path][method].as<JsonObject>();
            operation["security"].add<JsonObject>()["session"].to<JsonArray>();
            JsonResponse(operation["responses"].as<JsonObject>(), "401", "Not logged in, or the session ended (UNAUTHORIZED)", "Error");
        }

        void BuildLoginPaths(const JsonObject paths)
        {
            {
                const JsonObject post = paths["/login"]["post"].to<JsonObject>();
                post["operationId"] = "login";
                post["tags"].add("auth");
                post["summary"] = "Log in";
                post["description"] = "Gives a session token: send it as Authorization: Bearer <token> (WebSocket: /ws/v1?token=<token>). "
                                      "admin / admin until changed. A session ends after 30 minutes unused. 5 wrong attempts: wait a minute.";
                RequestBody(post, "LoginRequest", "The user and the password");
                const JsonObject responses = post["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Logged in", "Login");
                JsonResponse(responses, "400", "Malformed request (BAD_REQUEST, UNKNOWN_FIELD)", "Error");
                JsonResponse(responses, "401", "Wrong user or password (UNAUTHORIZED)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
                JsonResponse(responses, "429", "Too many wrong attempts: wait a minute (TOO_MANY_ATTEMPTS)", "Error");
            }
            {
                const JsonObject post = paths["/logout"]["post"].to<JsonObject>();
                post["operationId"] = "logout";
                post["tags"].add("auth");
                post["summary"] = "Log out";
                post["description"] = "Ends the session of the token sent. Always answers ok.";
                JsonResponse(post["responses"].to<JsonObject>(), "200", "Logged out", "Ok");
            }
            {
                const JsonObject get = paths["/session"]["get"].to<JsonObject>();
                get["operationId"] = "getSession";
                get["tags"].add("auth");
                get["summary"] = "Is the token a live session?";
                get["description"] = "Whether the token is a live session.";
                JsonResponse(get["responses"].to<JsonObject>(), "200", "The session", "Session");
            }
            {
                const JsonObject post = paths["/password"]["post"].to<JsonObject>();
                post["operationId"] = "changePassword";
                post["tags"].add("auth");
                post["summary"] = "Change the user and the password";
                post["description"] = "Needs a login and the current password (401 also means it is wrong). Kept as a salted hash. Other sessions end.";
                RequestBody(post, "PasswordRequest", "The current password, the new one and, optionally, a new user");
                const JsonObject responses = post["responses"].to<JsonObject>();
                JsonResponse(responses, "200", "Changed", "Ok");
                JsonResponse(responses, "400", "Malformed request (BAD_REQUEST, UNKNOWN_FIELD)", "Error");
                JsonResponse(responses, "415", "Content-Type must be application/json (BAD_REQUEST)", "Error");
                JsonResponse(responses, "422", "Password not 6 to 64 characters, or a bad user name (INVALID_VALUE)", "Error");
                JsonResponse(responses, "500", "It could not be saved (INTERNAL)", "Error");
                RequireLogin(paths, "/password", "post");
            }

            RequireLogin(paths, "/settings", "put");
            RequireLogin(paths, "/log", "get");
            RequireLogin(paths, "/restart", "post");
            RequireLogin(paths, "/pump/clear", "post");
            RequireLogin(paths, "/remote", "put");
            RequireLogin(paths, "/hostname", "put");
            RequireLogin(paths, "/wifi", "put");
            RequireLogin(paths, "/firmware", "post");
        }

        void BuildLoginSchemas(const JsonObject schemas)
        {
            {
                const JsonObject login = schemas["LoginRequest"].to<JsonObject>();
                login["type"] = "object";
                login["additionalProperties"] = false;
                Required(login, {"user", "password"});
                const JsonObject p = login["properties"].to<JsonObject>();
                Property(p, "user", "string", "The user name (admin until changed).");
                Property(p, "password", "string", "The password (admin until changed).");
            }
            {
                const JsonObject login = schemas["Login"].to<JsonObject>();
                login["type"] = "object";
                Required(login, {"ok", "token", "user", "isDefault"});
                const JsonObject p = login["properties"].to<JsonObject>();
                Property(p, "ok", "boolean", "true");
                Property(p, "token", "string", "The session token.");
                Property(p, "user", "string", "The user name.");
                Property(p, "isDefault", "boolean", "The password is still admin.");
            }
            {
                const JsonObject session = schemas["Session"].to<JsonObject>();
                session["type"] = "object";
                Required(session, {"authenticated"});
                const JsonObject p = session["properties"].to<JsonObject>();
                Property(p, "authenticated", "boolean", "The token is a live session.");
                Property(p, "user", "string", "The user name. Only when authenticated.");
                Property(p, "isDefault", "boolean", "The password is still the default. Only when authenticated.");
            }
            {
                const JsonObject request = schemas["PasswordRequest"].to<JsonObject>();
                request["type"] = "object";
                request["additionalProperties"] = false;
                Required(request, {"current", "password"});
                const JsonObject p = request["properties"].to<JsonObject>();
                Property(p, "current", "string", "The current password.");
                Property(p, "password", "string", "The new password: 6 to 64 characters.");
                Property(p, "user", "string", "New user name; left out: it stays.");
            }
        }

        // ---------------------------------------------------------------- schemas

        void BuildPumpState(const JsonObject schemas)
        {
            const JsonObject schema = schemas["PumpState"].to<JsonObject>();
            schema["type"] = "object";
            schema["description"] = "The pump (the same object as the WebSocket event pump.state).";
            Required(schema, {"mode", "on", "cooldown", "fault", "onAt", "offAt", "cooldownAt"});

            const JsonObject properties = schema["properties"].to<JsonObject>();

            const JsonObject mode = properties["mode"].to<JsonObject>();
            mode["type"] = "string";
            mode["description"] = "What the pump is doing: fault takes priority, then running, then cooldown.";
            const JsonArray modes = mode["enum"].to<JsonArray>();
            for (const PumpMode m : {PumpMode::Idle, PumpMode::Running, PumpMode::Cooldown, PumpMode::Fault})
                modes.add(Codec::ModeName(m));

            Property(properties, "on", "boolean", "The relay is on.");
            Property(properties, "cooldown", "boolean", "The pump is resting after a run: the rest grows with how long it ran, up to pumpCooldownTimeM after pumpMaxTimeOnM.");

            const JsonObject fault = properties["fault"].to<JsonObject>();
            fault["type"] = "string";
            fault["description"] = "noTime: the clock is not synchronized yet. sensorInconsistent: the high level sensor "
                                   "sees water while the low one does not. noLevel: the water level mode has had no level for levelLostStopS seconds. Faults switch the pump off and clear by themselves, except pumpDry: the water did not rise in the readings after a start three times in a row; the pump stays off until POST /pump/clear (it survives a restart).";
            const JsonArray faults = fault["enum"].to<JsonArray>();
            for (const PumpFault f : {PumpFault::None, PumpFault::NoTime, PumpFault::SensorInconsistent, PumpFault::NoLevel, PumpFault::PumpDry})
                faults.add(Codec::FaultName(f));

            for (const char* name : {"restS", "lastRunS", "lastRestS"})
            {
                const JsonObject seconds = properties[name].to<JsonObject>();
                seconds["type"] = "integer";
                seconds["description"] = std::string(name) == "restS" ? "How long the current or last rest lasts, from cooldownAt. It grows with how long the pump ran, up to pumpCooldownTimeM."
                                       : std::string(name) == "lastRunS" ? "Seconds the pump ran the last time it was on."
                                                                         : "Seconds the pump was off before its last run (0 = unknown).";
            }

            for (const char* name : {"onAt", "offAt", "cooldownAt"})
            {
                const JsonObject time = properties[name].to<JsonObject>();
                time["type"] = "integer";
                time["format"] = "int64";
                time["description"] = "Unix time in seconds (UTC) of the last start / last stop / start of the cooldown. "
                                      "0 = never.";
            }
        }

        void BuildSmallSchemas(const JsonObject schemas)
        {
            {
                const JsonObject level = schemas["Level"].to<JsonObject>();
                level["type"] = "object";
                level["description"] = "Water level above the tank bottom (the WebSocket event tank.level). The tank's scale (heightCm, distanceMarginCm, the start and stop levels) is in the settings, not in every reading.";
                Required(level, {"cm"});
                const JsonObject levelProperties = level["properties"].to<JsonObject>();
                NullableNumber(levelProperties, "cm",
                               "Level in cm with 0.1 resolution: heightCm minus the measured distance. null while unknown.");
                Property(levelProperties, "distanceCm", "number",
                         "What the sensor measured: the distance from the sensor down to the water. A value above heightCm means "
                         "heightCm does not fit the tank. Left out while the level is unknown.");
            }
            {
                const JsonObject xkc = schemas["Xkc"].to<JsonObject>();
                xkc["type"] = "object";
                xkc["description"] = "The XKC level sensors (the event tank.xkc). Only the sensors that exist appear. true: it detects water; false: it does not; null: not confirmed (just started, or the sensor node cannot be reached).";
                const JsonObject properties = xkc["properties"].to<JsonObject>();
                for (const char* name : {"low", "high"})
                {
                    const JsonObject sensor = properties[name].to<JsonObject>();
                    sensor["type"] = "boolean";
                    sensor["nullable"] = true;
                }
                const JsonObject approaching = properties["approaching"].to<JsonObject>();
                approaching["type"] = "object";
                approaching["description"] = "true for a sensor that sees water but has not held it for xkcConfirmS yet (its low / high state is still false).";
                for (const char* name : {"low", "high"}) approaching["properties"][name]["type"] = "boolean";

                const JsonObject leaving = properties["leaving"].to<JsonObject>();
                leaving["type"] = "object";
                leaving["description"] = "true for a sensor that no longer sees water but has not held that for xkcConfirmS yet (its low / high state is still true).";
                for (const char* name : {"low", "high"}) leaving["properties"][name]["type"] = "boolean";
            }
            {
                const JsonObject sensor = schemas["SensorRange"].to<JsonObject>();
                sensor["type"] = "object";
                sensor["description"] = "What the distance sensor can measure, as distances from the sensor to the water. "
                                        "The level can range from max(0, heightCm - maxDistanceCm) to heightCm - minDistanceCm.";
                Required(sensor, {"minDistanceCm", "maxDistanceCm"});
                const JsonObject properties = sensor["properties"].to<JsonObject>();
                Property(properties, "minDistanceCm", "number", "The closest distance it can measure (its blind zone ends here).");
                Property(properties, "maxDistanceCm", "number", "The farthest distance it can measure.");
            }
            {
                const JsonObject weather = schemas["Weather"].to<JsonObject>();
                weather["type"] = "object";
                weather["description"] = "Air temperature and humidity at the tank (the WebSocket event tank.weather).";
                Required(weather, {"temperatureC", "humidity", "heatIndexC"});
                const JsonObject properties = weather["properties"].to<JsonObject>();
                NullableNumber(properties, "temperatureC", "Degrees Celsius. null while there is no valid reading.");
                NullableNumber(properties, "humidity", "Relative humidity in percent. null while there is no valid reading.");
                NullableNumber(properties, "heatIndexC", "The \"feels like\" temperature in degrees Celsius. null while unknown.");
            }
            {
                const JsonObject battery = schemas["Battery"].to<JsonObject>();
                battery["type"] = "object";
                battery["description"] = "The battery (the WebSocket event tank.battery). Only on a device whose profile has one.";
                Required(battery, {"connected", "volts", "percent", "status"});
                const JsonObject p = battery["properties"].to<JsonObject>();
                Property(p, "connected", "boolean", "The voltage looks like a battery (2 to 4.8 V).");
                NullableNumber(p, "volts", "The battery voltage, calibration included. null before the first reading.");
                NullableNumber(p, "percent", "The charge, from the Li-ion curve. null before the first reading or with no battery.");
                const JsonObject status = p["status"].to<JsonObject>();
                status["type"] = "string";
                for (const char* name : {"unknown", "none", "ok", "low", "critical"}) status["enum"].add(name);
            }
            {
                const JsonObject state = schemas["State"].to<JsonObject>();
                state["type"] = "object";
                const JsonObject properties = state["properties"].to<JsonObject>();
                SchemaRef(properties["pump"].to<JsonObject>(), "PumpState");
                SchemaRef(properties["level"].to<JsonObject>(), "Level");
                SchemaRef(properties["sensor"].to<JsonObject>(), "SensorRange");
                SchemaRef(properties["weather"].to<JsonObject>(), "Weather");
                SchemaRef(properties["xkc"].to<JsonObject>(), "Xkc");
                SchemaRef(properties["battery"].to<JsonObject>(), "Battery");
                Property(properties, "settingsRev", "integer", "Changes whenever this device's settings change: a client that holds a copy reads them again.");
                state["description"] = "Every block is present only when the device has the matching feature (see Info.features): pump needs a relay, level a distance sensor, weather a DHT sensor. sensor is left out while the range is unknown.";
            }
            {
                const JsonObject command = schemas["PumpCommand"].to<JsonObject>();
                command["type"] = "object";
                Required(command, {"on"});
                Property(command["properties"].to<JsonObject>(), "on", "boolean", "true switches the pump on, false off.");
            }
            {
                const JsonObject ok = schemas["Ok"].to<JsonObject>();
                ok["type"] = "object";
                Required(ok, {"ok"});
                const JsonObject flag = ok["properties"]["ok"].to<JsonObject>();
                flag["type"] = "boolean";
                flag["enum"].add(true);
            }
            {
                const JsonObject error = schemas["Error"].to<JsonObject>();
                error["type"] = "object";
                Required(error, {"ok", "err"});
                const JsonObject properties = error["properties"].to<JsonObject>();
                const JsonObject flag = properties["ok"].to<JsonObject>();
                flag["type"] = "boolean";
                flag["enum"].add(false);
                const JsonObject code = properties["err"].to<JsonObject>();
                code["type"] = "string";
                code["description"] = "A stable error code.";
                const JsonArray codes = code["enum"].to<JsonArray>();
                for (const ErrorCode c : kErrorCodes) codes.add(ErrorCodeName(c));
            }
        }

        void BuildInfo(const JsonObject schemas)
        {
            const JsonObject info = schemas["Info"].to<JsonObject>();
            info["type"] = "object";
            Required(info, {"firmware", "features", "update", "device"});
            const JsonObject properties = info["properties"].to<JsonObject>();

            const JsonObject firmware = properties["firmware"].to<JsonObject>();
            firmware["type"] = "object";
            Required(firmware, {"name", "version", "buildTime", "target", "idfVersion", "partition", "slotBytes", "imageBytes", "state"});
            const JsonObject f = firmware["properties"].to<JsonObject>();
            Property(f, "name", "string", "Always WaterPumpController.");
            Property(f, "version", "string", "git describe of the source the firmware was built from, for example 2ff725e or 2ff725e-dirty.");
            Property(f, "buildTime", "string", "When it was built, ISO 8601 in UTC.");
            Property(f, "target", "string", "What it was built for: the PlatformIO environment, for example esp32u-devkit. A file built for another target must not be installed.");
            Property(f, "idfVersion", "string", "The ESP-IDF version of the Arduino core it runs on.");
            Property(f, "partition", "string", "The slot it runs from (app0 or app1). An update goes to the other one.");
            Property(f, "slotBytes", "integer", "Size of one firmware slot in bytes: an update file must fit in it.");
            Property(f, "imageBytes", "integer", "Size of the running image in bytes.");
            const JsonObject state = f["state"].to<JsonObject>();
            state["type"] = "string";
            state["description"] = "testing: just updated over the air and being tested; it rolls back if the test fails. "
                                   "valid: flashed over USB, or an update that passed its test.";
            const JsonArray states = state["enum"].to<JsonArray>();
            for (const ImageState s : {ImageState::Valid, ImageState::Testing, ImageState::Unknown})
                states.add(Codec::ImageStateName(s));

            const JsonObject features = properties["features"].to<JsonObject>();
            features["type"] = "object";
            features["description"] = "What this device has. A client should show only what exists: the state leaves out the blocks "
                                      "of what is missing.";
            Required(features, {"pump", "pumpSensors", "pumpAutomatic", "level", "weather", "xkc", "xkcLocal", "levelLocal", "weatherLocal", "remote", "battery", "led"});
            const JsonObject ft = features["properties"].to<JsonObject>();
            Property(ft, "pump", "boolean", "A relay is wired: the pump can be started and stopped.");
            Property(ft, "pumpSensors", "boolean", "Both XKC level sensors are wired: the pump can run by itself.");
            Property(ft, "pumpAutomatic", "boolean", "The sensors really start and stop the pump (the setting pumpMode and the sensors it needs).");
            Property(ft, "level", "boolean", "A water level exists: a distance sensor here, or on the sensor node.");
            Property(ft, "weather", "boolean", "A temperature and humidity reading exists, here or on the sensor node.");
            Property(ft, "xkc", "boolean", "At least one XKC level sensor state exists, here or on the sensor node.");
            Property(ft, "xkcLocal", "boolean", "The device has its own XKC sensors (their settings can be changed here).");
            Property(ft, "levelLocal", "boolean", "The device has its own distance sensor (its settings can be changed here).");
            Property(ft, "weatherLocal", "boolean", "The device has its own weather sensor (its settings can be changed here).");
            Property(ft, "remote", "boolean", "The device can take sensor data from a sensor node: an address can be set with PUT /remote.");
            Property(ft, "battery", "boolean", "The device measures its battery (state.battery).");
            Property(ft, "led", "boolean", "The device has an RGB LED: its brightness is the settings ledDayPercent and ledNightPercent.");

            const JsonObject update = properties["update"].to<JsonObject>();
            update["type"] = "object";
            Required(update, {"last", "reason", "testSecondsLeft"});
            const JsonObject u = update["properties"].to<JsonObject>();
            const JsonObject last = u["last"].to<JsonObject>();
            last["type"] = "string";
            last["description"] = "The outcome of the most recent over-the-air update.";
            const JsonArray results = last["enum"].to<JsonArray>();
            for (const UpdateResult r : {UpdateResult::None, UpdateResult::Succeeded, UpdateResult::RolledBack})
                results.add(Codec::UpdateResultName(r));
            Property(u, "reason", "string", "Why the last update was rolled back. Empty otherwise.");
            NullableNumber(u, "testSecondsLeft", "While the firmware is being tested: seconds until the test gives up. null otherwise.");

            const JsonObject device = properties["device"].to<JsonObject>();
            device["type"] = "object";
            Required(device, {"time", "timeSynced", "uptimeS", "resetReason", "freeHeap", "minFreeHeap"});
            const JsonObject d = device["properties"].to<JsonObject>();
            Property(d, "time", "integer", "The device's clock, Unix seconds (UTC). Meaningful when timeSynced is true.");
            Property(d, "timeSynced", "boolean", "The clock has been set from the internet.");
            Property(d, "uptimeS", "integer", "Seconds since the last start.");
            Property(d, "resetReason", "string", "Why it last restarted: poweron, software, panic, taskWatchdog, brownout...");
            Property(d, "hostname", "string", "The name it answers to on the network, without .local. Left out when it has none.");
            Property(d, "hostnameDefault", "string", "The name of this firmware, without .local.");
            Property(d, "hostnameNext", "string", "The name it will have after the next restart. Only when it is not the one in use.");
            Property(d, "freeHeap", "integer", "Free memory in bytes.");
            Property(d, "minFreeHeap", "integer", "The lowest free memory in bytes since the last start.");
        }

        void BuildWifi(const JsonObject schemas)
        {
            const JsonObject wifi = schemas["Wifi"].to<JsonObject>();
            wifi["type"] = "object";
            Required(wifi, {"ssid", "connected", "ip", "rssiDbm", "gateway", "latencyMs", "saved", "trying", "lastChange"});
            const JsonObject p = wifi["properties"].to<JsonObject>();
            Property(p, "ssid", "string", "The network it is set to join.");
            Property(p, "connected", "boolean", "Connected to it now.");
            const JsonObject ip = p["ip"].to<JsonObject>();
            ip["type"] = "string";
            ip["nullable"] = true;
            ip["description"] = "Its address on the network. null when not connected.";
            NullableNumber(p, "rssiDbm", "Signal strength in dBm (about -30 excellent, -70 weak). null when not connected.");
            const JsonObject gateway = p["gateway"].to<JsonObject>();
            gateway["type"] = "string";
            gateway["nullable"] = true;
            gateway["description"] = "The default gateway (the router). null when not connected.";
            NullableNumber(p, "latencyMs", "Round trip to the gateway in ms, measured every 5 seconds. null when it does not answer or has not been measured yet.");
            Property(p, "saved", "boolean", "false: still using the network built into the firmware; true: the one set from the web page or this API.");
            Property(p, "trying", "boolean", "A change is being tried right now.");
            const JsonObject last = p["lastChange"].to<JsonObject>();
            last["type"] = "string";
            last["description"] = "The outcome of the last change since the device started: none, applied (kept) or reverted (it could not connect).";
            const JsonArray values = last["enum"].to<JsonArray>();
            for (const char* name : {"none", "applied", "reverted"}) values.add(name);

            const JsonObject request = schemas["WifiRequest"].to<JsonObject>();
            request["type"] = "object";
            request["additionalProperties"] = false;
            Required(request, {"ssid"});
            const JsonObject r = request["properties"].to<JsonObject>();
            const JsonObject ssid = r["ssid"].to<JsonObject>();
            ssid["type"] = "string";
            ssid["minLength"] = 1;
            ssid["maxLength"] = 32;
            ssid["description"] = "Network name (at most 32 bytes).";
            const JsonObject password = r["password"].to<JsonObject>();
            password["type"] = "string";
            password["maxLength"] = 63;
            password["writeOnly"] = true;
            password["description"] = "8 to 63 characters, or empty / missing for an open network.";
        }

        void BuildRemote(const JsonObject schemas)
        {
            const JsonObject empty = schemas["Empty"].to<JsonObject>();
            empty["type"] = "object";
            empty["description"] = "An empty JSON object: {}";
            empty["additionalProperties"] = false;

            const JsonObject remote = schemas["Remote"].to<JsonObject>();
            remote["type"] = "object";
            Required(remote, {"address", "linked", "everLinked", "lastContactS", "timeoutS", "error"});
            const JsonObject p = remote["properties"].to<JsonObject>();
            Property(p, "address", "string", "The sensor node's IPv4 address or name. Empty: none set.");
            Property(p, "linked", "boolean", "An answer arrived within timeoutS.");
            Property(p, "everLinked", "boolean", "An answer has arrived at least once since the address was set.");
            NullableNumber(p, "lastContactS", "Seconds since the last answer. null when there never was one.");
            Property(p, "timeoutS", "integer", "The timeout in use now (remoteTimeoutIdleS or remoteTimeoutActiveS): how long without an answer before the node counts as lost.");
            const JsonObject error = p["error"].to<JsonObject>();
            error["type"] = "string";
            error["nullable"] = true;
            error["description"] = "Why the last attempt failed. null when it did not.";

            const JsonObject held = schemas["RemoteSettings"].to<JsonObject>();
            held["type"] = "object";
            Required(held, {"known", "fresh"});
            const JsonObject h = held["properties"].to<JsonObject>();
            Property(h, "known", "boolean", "A copy exists (read from the node, or kept from an earlier run).");
            Property(h, "fresh", "boolean", "Read from the node since the address was set or the device started; false: the copy may be old.");
            Property(h, "ageS", "integer", "Seconds since it was read. Only when fresh.");
            Property(h, "settings", "object", "The sensor settings of the node by name (as in Settings). Only when known.");

            const JsonObject host = schemas["HostnameRequest"].to<JsonObject>();
            host["type"] = "object";
            host["additionalProperties"] = false;
            Required(host, {"hostname"});
            const JsonObject hp = host["properties"].to<JsonObject>()["hostname"].to<JsonObject>();
            hp["type"] = "string";
            hp["maxLength"] = 63;
            hp["description"] = "Letters, digits and hyphens, without .local; empty for the default name.";

            const JsonObject request = schemas["RemoteRequest"].to<JsonObject>();
            request["type"] = "object";
            request["additionalProperties"] = false;
            Required(request, {"address"});
            const JsonObject r = request["properties"].to<JsonObject>();
            const JsonObject address = r["address"].to<JsonObject>();
            address["type"] = "string";
            address["maxLength"] = 15;
            address["description"] = "An IPv4 address such as 192.168.100.50, a name such as WaterTank.local, or empty for none.";
        }

        void BuildLog(const JsonObject schemas)
        {
            const JsonObject log = schemas["Log"].to<JsonObject>();
            log["type"] = "object";
            Required(log, {"next", "lines"});
            const JsonObject properties = log["properties"].to<JsonObject>();
            Property(properties, "next", "integer", "Number of the newest line. Pass it as after to get only newer lines.");
            const JsonObject lines = properties["lines"].to<JsonObject>();
            lines["type"] = "array";
            const JsonObject item = lines["items"].to<JsonObject>();
            item["type"] = "object";
            Required(item, {"seq", "ms", "level", "tag", "message"});
            const JsonObject p = item["properties"].to<JsonObject>();
            Property(p, "seq", "integer", "Line number: grows with every line.");
            Property(p, "ms", "integer", "Milliseconds since the device started.");
            Property(p, "time", "integer", "Unix time in seconds (UTC) when it was written. Left out before the clock is set.");
            const JsonObject level = p["level"].to<JsonObject>();
            level["type"] = "string";
            const JsonArray levels = level["enum"].to<JsonArray>();
            for (const char* name : {"debug", "info", "warn", "error"}) levels.add(name);
            Property(p, "tag", "string", "The part of the firmware that wrote it, e.g. PumpController.");
            Property(p, "message", "string", "The text, cut to 200 characters.");
            Property(p, "system", "boolean", "true for a line written by a library or the ESP-IDF (WiFi, HTTP client...), the same lines the serial monitor shows. Left out for the firmware's own lines.");
        }

        // The settings, straight from the table the firmware validates with.
        void BuildSettings(const JsonObject schemas)
        {
            const Settings defaults;

            const JsonObject full = schemas["Settings"].to<JsonObject>();
            full["type"] = "object";
            full["description"] = "All settings. criticalLevelCm < minLevelCm < heightCm must hold.";
            const JsonArray required = full["required"].to<JsonArray>();
            const JsonObject fullProperties = full["properties"].to<JsonObject>();

            const JsonObject update = schemas["SettingsUpdate"].to<JsonObject>();
            update["type"] = "object";
            update["description"] = "One or more settings to change. Unknown names are refused.";
            update["minProperties"] = 1;
            update["additionalProperties"] = false;
            const JsonObject updateProperties = update["properties"].to<JsonObject>();

            for (size_t i = 0; i < SettingFieldCount(); ++i)
            {
                const SettingField& field = SettingFieldAt(i);
                required.add(field.name);

                for (const JsonObject properties : {fullProperties, updateProperties})
                {
                    const JsonObject property = properties[field.name].to<JsonObject>();
                    property["type"] = "integer";
                    property["minimum"] = field.min;
                    property["maximum"] = field.max;
                    property["default"] = defaults.*(field.member);
                    if (properties == fullProperties) property["description"] = field.description;   // said once: the update takes the same names
                }
            }
        }
    }

    std::string BuildDocument()
    {
        JsonDocument doc;
        doc["openapi"] = "3.0.3";

        const JsonObject info = doc["info"].to<JsonObject>();
        info["title"] = "WaterPumpController REST API";
        info["version"] = kApiVersion;
        info["description"] = "Reads and controls a water tank pump. The same data and commands are available as a WebSocket at "
                              "/ws/v1, which also pushes events. Unknown paths answer 404 and wrong methods 405, as the same "
                              "error JSON. Reads (but the log) and the pump need no login; the other writes do (POST /login). Plain HTTP: use it on a trusted network.";

        doc["servers"].add<JsonObject>()["url"] = "/api/v1";

        const JsonObject paths = doc["paths"].to<JsonObject>();
        BuildPaths(paths);
        BuildLoginPaths(paths);

        const JsonObject schemas = doc["components"]["schemas"].to<JsonObject>();
        BuildPumpState(schemas);
        BuildSmallSchemas(schemas);
        BuildSettings(schemas);
        BuildInfo(schemas);
        BuildLog(schemas);
        BuildWifi(schemas);
        BuildRemote(schemas);
        BuildLoginSchemas(schemas);

        const JsonObject session = doc["components"]["securitySchemes"]["session"].to<JsonObject>();
        session["type"] = "http";
        session["scheme"] = "bearer";
        session["description"] = "The token POST /login gives.";

        // One allocation of exactly the size: a string that grows by pushing characters doubles its buffer (32 KB, then 64 KB
        // while the old one is still held), and a device that has started WiFi does not always have that in one piece. This
        // document passing 32 KB made the start-up fail with std::bad_alloc.
        std::string out;
        out.reserve(measureJson(doc));
        serializeJson(doc, out);
        return out;
    }
}
