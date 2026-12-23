using System.Net;
using System.Text;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using TaskbarExpress;

static void Check(bool condition, string message)
{
    if (!condition)
        throw new Exception(message);
}

static void Reject(byte[] payload)
{
    try { Cargo.Parse(payload); }
    catch (InvalidDataException) { return; }
    catch (JsonException) { return; }
    throw new Exception("Invalid car accepted.");
}

// Both clients use these same files. The desktop test checks its export
// byte for byte against overhang.json.
var samples = Path.Combine(AppContext.BaseDirectory, "cars");
foreach (var file in Directory.GetFiles(samples, "*.json"))
    Cargo.Parse(File.ReadAllBytes(file));
foreach (var file in Directory.GetFiles(Path.Combine(samples, "invalid"), "*.json"))
    Reject(File.ReadAllBytes(file));
foreach (var row in new[] { "[0,0,3,0,0]", "[15,0,2,0,0]", "[0,0,1,17,0]", "[0,0,1,0,1]",
                            "[0,0,1,0,2]", "[1,0,1,0,0]", "[0,0,1,0,0,5]", "null" })
    Reject(Encoding.UTF8.GetBytes("{\"version\":1,\"pieces\":[" + row + "]}"));
Reject("""{"version":1,"pieces":[[0,0,1,0,0]],"path":"private"}"""u8.ToArray());
Reject(new byte[8193]);

var cargo = Cargo.Parse(File.ReadAllBytes(Path.Combine(samples, "overhang.json")));
var dbPath = Path.Combine(Path.GetTempPath(), $"train-test-{Guid.NewGuid():N}.sqlite");
try
{
    var now = DateTimeOffset.UtcNow;
    var store = new TrainStore(dbPath);
    Check(store.Stats(now) == new Totals(0, 0, 0), "Empty stats");
    Check(store.Browse(null, null, null, 9).Count == 0, "Empty train");
    store.Publish(cargo, now.AddDays(-1));
    var numbers = await Task.WhenAll(Enumerable.Range(0, 8)
        .Select(_ => Task.Run(() => store.Publish(cargo, now))));
    Check(numbers.Distinct().Count() == 8, "Car numbers collided");
    Check(store.Stats(now) == new Totals(9, 63, 8), "24-hour boundary");
    store.Remove(5);
    store.Remove(9);

    // Close every SQLite handle before checking recovery and number reuse.
    SqliteConnection.ClearAllPools();
    var reopened = new TrainStore(dbPath);
    Check(reopened.Stats(now) == new Totals(7, 49, 6), "Removal or restart");
    var builder = WebApplication.CreateBuilder(new WebApplicationOptions
    {
        EnvironmentName = Environments.Production,
        WebRootPath = Path.Combine(AppContext.BaseDirectory, "wwwroot")
    });
    builder.Logging.ClearProviders();
    builder.WebHost.UseUrls("http://127.0.0.1:0");
    await using var app = builder.Build();
    TrainApi.Map(app, reopened);
    Hub.Map(app, reopened);
    TrainApi.MapLocalDock(app, reopened);
    ShippingApi.Map(app, reopened);
    var clock = new ReviewClock();
    var sessions = new ReviewSessions(clock);
    AdminApi.Map(app, reopened, sessions);
    await app.StartAsync();
    using var client = new HttpClient { BaseAddress = new Uri(app.Urls.Single()) };

    async Task Page(string query, params int[] expected)
    {
        var cars = await client.GetFromJsonAsync<Car[]>("/api/train?" + query);
        Check(cars!.Select(c => c.Number).SequenceEqual(expected.Select(n => (long)n)), query);
        foreach (var car in cars!)
            Cargo.Parse(Encoding.UTF8.GetBytes(car.Cargo.GetRawText()));
    }

    await Page("limit=2", 7, 8);
    Check(reopened.Publish(cargo, now) == 10, "Removed number reused");
    await Page("before=7&limit=3", 3, 4, 6);
    await Page("after=8", 10);
    await Page("around=6&limit=3", 4, 6, 7);
    await Page("after=10");
    Check((await client.GetAsync("/api/train?around=5")).StatusCode == HttpStatusCode.NotFound,
          "Removed car returned");
    foreach (var q in new[] { "limit=0", "limit=32", "after=-1", "after=1&before=2", "around=1&limit=2" })
        Check((await client.GetAsync("/api/train?" + q)).StatusCode == HttpStatusCode.BadRequest, q);
    Check(await client.GetFromJsonAsync<Totals>("/api/stats") == new Totals(8, 56, 7), "API totals");
    Check((await client.PostAsync("/api/train", null)).StatusCode == HttpStatusCode.MethodNotAllowed,
          "Unexpected public write route");

    // Fill the disposable test train to 1,000 visible cars, including
    // two gaps. One ride must still cost a single small page.
    for (int i = 8; i < 1000; i++)
        reopened.Publish(cargo, now);
    await Page("limit=5", 998, 999, 1000, 1001, 1002);
    await Page("before=998&limit=5", 993, 994, 995, 996, 997);
    await Page("around=500&limit=9", 496, 497, 498, 499, 500, 501, 502, 503, 504);
    Check(await client.GetFromJsonAsync<Totals>("/api/stats") == new Totals(1000, 7000, 999),
          "Large train lost bloks or counted removed cars");

    // Only the local game should load the wagon. Failed drops must leave
    // the next number available and a successful drop must be readable.
    var json = File.ReadAllText(Path.Combine(samples, "overhang.json"));
    Task<HttpResponseMessage> Drop(string body) =>
        client.PostAsync("/local/dock", new StringContent(body, Encoding.UTF8, "application/json"));
    Check((await Drop(json)).StatusCode == HttpStatusCode.Forbidden, "Missing dock header");
    client.DefaultRequestHeaders.Add("X-Blokaroka-Dock", "1");
    client.DefaultRequestHeaders.Add("Origin", "https://example.org");
    Check((await Drop(json)).StatusCode == HttpStatusCode.Forbidden, "Browser drop");
    client.DefaultRequestHeaders.Remove("Origin");
    Check((await Drop("{}")).StatusCode == HttpStatusCode.BadRequest, "Invalid drop");
    Check((await Drop(new string(' ', 8193))).StatusCode == HttpStatusCode.BadRequest, "Large drop");
    using var response = await Drop(json);
    var delivered = await response.Content.ReadFromJsonAsync<Car[]>();
    Check(delivered!.Single().Number == 1003, "Wrong departure number");
    await Page("limit=1", 1003);
    await ShippingTests.Run(client, reopened, dbPath, samples);
    await AdminTests.Run(client, reopened, sessions, clock, cargo);
    // Crawlers receive complete previews without running the web client.
    // The server's image cache must respect withdrawals immediately.
    var home = await client.GetStringAsync("/");
    Check(home.Contains($"{Hub.Public}/brand/share.png") && !home.Contains("{{"), "Hub template");
    var number = reopened.Publish(cargo, now);
    var pageUrl = $"/train/{number}";
    var imageUrl = $"/share/{number}.png";
    var html = await client.GetStringAsync(pageUrl);
    const string analytics = "src=\"/analytics.js\"";
    Check(home.Split(analytics).Length == 2 && html.Split(analytics).Length == 2, "Public analytics");
    Check(!(await client.GetStringAsync("/admin")).Contains(analytics), "Review station analytics");
    // Both Store buttons should keep the same source across shared car pages.
    const string storeButton = "href=\"https://apps.microsoft.com/detail/9n1chd6cdjdc?cid=blokaroka\"";
    Check(home.Split(storeButton).Length == 3 && html.Split(storeButton).Length == 3, "Store campaign links");
    foreach (var (path, campaign) in new[]
    {
        ("/?t=github", "github"),
        ("/?t=swg-h4-v3", "silverwaregames"),
        ("/?t=swg-g14-v3", "silverwaregames"),
        (pageUrl + "?t=swg-article", "silverwaregames"),
        ("/?t=unknown-source&cid=untrusted", "blokaroka")
    })
    {
        var page = await client.GetStringAsync(path);
        var expected = storeButton.Replace("cid=blokaroka", "cid=" + campaign);
        Check(page.Split(expected).Length == 3 && !page.Contains("untrusted"), "Campaign for " + path);
    }
    Check(html.Contains(Hub.Public + pageUrl) && html.Contains(Hub.Public + imageUrl), "Car preview");
    var png = await client.GetByteArrayAsync(imageUrl);
    Check(png.Length > 24 && png[0] == 137 && Encoding.ASCII.GetString(png, 1, 3) == "PNG", "Preview PNG");
    reopened.Remove(number);
    var missing = await client.GetAsync(pageUrl);
    Check(!(await missing.Content.ReadAsStringAsync()).Contains(analytics), "Removed car analytics");
    Check(missing.StatusCode == HttpStatusCode.NotFound
          && (await missing.Content.ReadAsStringAsync()).Contains("noindex"), "Removed page still indexed");
    Check((await client.GetAsync(imageUrl)).StatusCode == HttpStatusCode.NotFound, "Removed preview still public");
    await app.StopAsync();
    Console.WriteLine("Train fixtures, SQLite and HTTP checks passed.");
}
finally
{
    SqliteConnection.ClearAllPools();
    File.Delete(dbPath);
    File.Delete(dbPath + "-shm");
    File.Delete(dbPath + "-wal");
}
