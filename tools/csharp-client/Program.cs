// A client that learns the REST API from the device itself.
//
// It downloads /api/v1/openapi.json when it starts and builds everything from it: the endpoints, the settings and their
// limits. Nothing is hard-coded except the address of that one document, so it keeps working when the firmware gains
// endpoints or settings.
//
// Usage:  dotnet run -- [http://<device-ip>] [setting=value ...]
//   dotnet run -- http://192.168.100.247
//   dotnet run -- http://192.168.100.247 pumpMaxTimeOnM=15 medianWindow=7

using System.Text;
using System.Text.Json;

var baseUrl = args.FirstOrDefault(a => a.StartsWith("http", StringComparison.OrdinalIgnoreCase)) ?? "http://192.168.100.247";
var changes = args.Where(a => a.Contains('=') && !a.StartsWith("http", StringComparison.OrdinalIgnoreCase)).ToList();

using var http = new HttpClient { BaseAddress = new Uri(baseUrl), Timeout = TimeSpan.FromSeconds(10) };

try
{
    // 1. Load the description of the API into memory.
    using var spec = JsonDocument.Parse(await http.GetStringAsync(Api.DocumentPath));
    var api = new Api(spec.RootElement);

    Console.WriteLine($"{api.Title}, API version {api.Version}, at {baseUrl}");
    Console.WriteLine("Endpoints (from the description):");
    foreach (var op in api.Operations.Values)
        Console.WriteLine($"  {op.Method,-5} {api.Prefix}{op.Path,-14} {op.Id,-20} {op.Summary}");

    // 2. Call an operation by its id.
    var state = await api.CallAsync(http, "getState");
    using var stateDoc = JsonDocument.Parse(state.Body);
    var pump = stateDoc.RootElement.GetProperty("pump");
    var level = stateDoc.RootElement.GetProperty("level").GetProperty("cm");
    Console.WriteLine();
    Console.WriteLine($"Pump: {pump.GetProperty("mode").GetString()} (on: {pump.GetProperty("on").GetBoolean()})");
    Console.WriteLine($"Level: {(level.ValueKind == JsonValueKind.Null ? "unknown" : level.GetDouble() + " cm")}");
    if (stateDoc.RootElement.TryGetProperty("sensor", out var sensor))
        Console.WriteLine($"Distance sensor measures {sensor.GetProperty("minDistanceCm").GetDouble()} to " +
                          $"{sensor.GetProperty("maxDistanceCm").GetDouble()} cm");
    if (stateDoc.RootElement.TryGetProperty("weather", out var weather) && weather.GetProperty("temperatureC").ValueKind != JsonValueKind.Null)
        Console.WriteLine($"Weather: {weather.GetProperty("temperatureC").GetDouble()} C, {weather.GetProperty("humidity").GetDouble()} %");

    // 3. Settings: the limits come from the description, so a value is checked here before it is sent.
    foreach (var change in changes)
    {
        var parts = change.Split('=', 2);
        var problem = api.CheckSetting(parts[0], parts[1], out var number);
        if (problem != null)
        {
            Console.WriteLine($"\nNot sent: {problem}");
            continue;
        }

        var result = await api.CallAsync(http, "updateSettings", $"{{\"{parts[0]}\":{number}}}");
        Console.WriteLine($"\nupdateSettings {parts[0]}={number} -> HTTP {result.Status} {result.Body}");
    }

    var settings = JsonDocument.Parse((await api.CallAsync(http, "getSettings")).Body).RootElement;
    Console.WriteLine("\nSettings (value, allowed range):");
    foreach (var s in api.Settings.Values)
        Console.WriteLine($"  {s.Name,-26} {settings.GetProperty(s.Name).GetInt32(),6}   {s.Min}..{s.Max}");
}
catch (HttpRequestException e)
{
    Console.WriteLine($"Cannot reach the device at {baseUrl}: {e.Message}");
    return 1;
}
catch (TaskCanceledException)
{
    Console.WriteLine($"No answer from {baseUrl} within 10 seconds.");
    return 1;
}

return 0;

/// What the program learned from the OpenAPI document.
sealed class Api
{
    public const string DocumentPath = "/api/v1/openapi.json";

    public sealed record Operation(string Id, string Method, string Path, string Summary);
    public sealed record Setting(string Name, int Min, int Max, int Default);
    public sealed record Reply(int Status, string Body);

    public string Title { get; }
    public string Version { get; }
    public string Prefix { get; }                                   // "/api/v1"
    public Dictionary<string, Operation> Operations { get; } = new();
    public Dictionary<string, Setting> Settings { get; } = new();

    public Api(JsonElement root)
    {
        Title = root.GetProperty("info").GetProperty("title").GetString()!;
        Version = root.GetProperty("info").GetProperty("version").GetString()!;
        Prefix = root.GetProperty("servers")[0].GetProperty("url").GetString()!.TrimEnd('/');

        foreach (var path in root.GetProperty("paths").EnumerateObject())
            foreach (var method in path.Value.EnumerateObject())
            {
                var id = method.Value.GetProperty("operationId").GetString()!;
                Operations[id] = new Operation(id, method.Name.ToUpperInvariant(), path.Name,
                                               method.Value.GetProperty("summary").GetString()!);
            }

        // The settings and their limits, as the firmware validates them.
        foreach (var p in root.GetProperty("components").GetProperty("schemas").GetProperty("Settings").GetProperty("properties").EnumerateObject())
            Settings[p.Name] = new Setting(p.Name, p.Value.GetProperty("minimum").GetInt32(), p.Value.GetProperty("maximum").GetInt32(),
                                           p.Value.GetProperty("default").GetInt32());
    }

    /// Null when the setting exists and the value is an integer inside its range; otherwise what is wrong.
    public string? CheckSetting(string name, string text, out int value)
    {
        value = 0;
        if (!Settings.TryGetValue(name, out var setting))
            return $"'{name}' is not a setting. Known: {string.Join(", ", Settings.Keys)}";
        if (!int.TryParse(text, out value))
            return $"'{text}' is not an integer";
        if (value < setting.Min || value > setting.Max)
            return $"{name} must be between {setting.Min} and {setting.Max} (default {setting.Default})";
        return null;
    }

    public async Task<Reply> CallAsync(HttpClient http, string operationId, string? jsonBody = null)
    {
        var op = Operations[operationId];
        using var request = new HttpRequestMessage(new HttpMethod(op.Method), Prefix + op.Path);
        if (jsonBody != null) request.Content = new StringContent(jsonBody, Encoding.UTF8, "application/json");

        using var response = await http.SendAsync(request);
        return new Reply((int)response.StatusCode, await response.Content.ReadAsStringAsync());
    }
}
