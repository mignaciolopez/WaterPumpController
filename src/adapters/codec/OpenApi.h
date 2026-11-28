#pragma once

#include <string>

/// An OpenAPI 3.0 description of the REST API (docs/rest-api.md), served by the device at /api/v1/openapi.json.
///
/// A client (C#, JavaScript, Python...) can fetch it at run time and use it to build requests, validate input, or
/// generate a typed client. It is built from the same tables the firmware uses (the settings table with its ranges and
/// defaults, the error codes, the pump modes), so it cannot drift away from what the device accepts.
namespace CE::Adapters::OpenApi
{
    /// Where the device serves the document.
    constexpr const char* kPath = "/api/v1/openapi.json";

    /// The version of the REST API (the `/api/v1` part of the path). Not the firmware version.
    constexpr const char* kApiVersion = "1.0.0";

    /// Builds the whole document (about 10 KB of JSON). Call it once and keep the result.
    std::string BuildDocument();
}
