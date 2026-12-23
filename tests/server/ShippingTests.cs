using System.Net;
using System.Text;
using System.Text.Json;
using TaskbarExpress;

static class ShippingTests
{
    static void Check(bool ok, string message)
    {
        if (!ok) throw new Exception(message);
    }

    public static async Task Run(HttpClient client, TrainStore store, string path, string samples)
    {
        const string submit = "/api/shipments";
        const string status = submit + "/status";
        const string withdraw = submit + "/withdraw";
        var build = File.ReadAllText(Path.Combine(samples, "duck.json"));
        var initial = (await client.GetFromJsonAsync<Totals>("/api/stats"))!;
        string Key(int id) => id.ToString("x64");

        async Task<string> Post(string url, int key, string? data = null, int expected = 200)
        {
            using var request = new HttpRequestMessage(HttpMethod.Post, url);
            request.Headers.Add("X-Blokaroka", "1");
            request.Headers.Add("X-Train-Ticket", Key(key));
            if (data != null) request.Content = new StringContent(data, Encoding.UTF8, "application/json");
            using var response = await client.SendAsync(request);
            Check((int)response.StatusCode == expected, $"{url}: {response.StatusCode} expected {expected}");
            return await response.Content.ReadAsStringAsync();
        }

        Check((await client.PostAsync(submit, null)).StatusCode == HttpStatusCode.Forbidden, "Missing header");
        await Post(submit, 1, "{}", 400);
        await Post(submit, 1, new string(' ', 8193), 413);
        await Post(submit, 1, File.ReadAllText(Path.Combine(samples, "invalid", "disconnected.json")), 400);
        Check(store.Queue(false).Count == 0, "Invalid input queued");
        var retries = await Task.WhenAll(Enumerable.Range(0, 8).Select(_ => Post(submit, 1, build)));
        Check(retries.Distinct().Count() == 1 && retries[0].Contains(Key(1)) &&
              retries[0].Contains("pending"), "Receipt lost or duplicate submissions");
        await Post(submit, 1, File.ReadAllText(Path.Combine(samples, "rocket.json")), 409);
        await Post(status, 99, expected: 404);
        await Post(withdraw, 99, expected: 404);
        await Post(submit + "/approve", 1, expected: 404);
        var pending = new TrainStore(path).Queue(false).Single();
        Check(await client.GetFromJsonAsync<Totals>("/api/stats") == initial &&
              store.Browse(null, null, null, 1).Single().Number == 1003, "Private build leaked");
        Check(pending.Cargo.Pieces.Length > 0 && (await Post(status, 1)).Contains("pending"), "Lost pending build");

        var decisions = await Task.WhenAll(Enumerable.Range(0, 4).Select(_ =>
            Task.Run(() => store.Decide(pending.Number, true))));
        var published = decisions.Single(s => s != null)!;
        Check(published.Number == 1004 && (await Post(status, 1)).Contains("/train/1004"), "No public link");
        Check((await Post(submit, 1, build)).Contains("approved"), "Retry after review");
        var page = await client.GetStringAsync("/api/train?around=1004&limit=1");
        Check(!page.Contains(Key(1)) && !page.Contains("ticket") && !page.Contains("receipt"), "Receipt leak");
        Check((await client.GetFromJsonAsync<Totals>("/api/stats"))!.Cars == initial.Cars + 1, "Approval count");
        const string report = "/api/train/1004/report?reason=";
        await Post(report + "custom", 0, expected: 400);
        await Post(report + "spam", 0);
        await Post(report + "spam", 0);
        Check(store.Queue(true).Single().Number == 1004, "Duplicate report");
        Check(store.DismissReports(1004) && store.Queue(true).Count == 0, "Dismiss failed");
        await Post(report + "other", 0);
        Check(store.Remove(1004) && store.Queue(true).Count == 0, "Removal left open reports");
        Check((await Post(status, 1)).Contains("removed"), "Removal lost receipt");
        await Post(report + "spam", 0, expected: 404);
        Check((await client.GetAsync("/api/train?around=1004")).StatusCode == HttpStatusCode.NotFound,
              "Removed car visible");
        Check(await client.GetFromJsonAsync<Totals>("/api/stats") == initial, "Removal totals");

        await Post(submit, 2, build);
        Check(store.Decide(store.Queue(false).Single().Number, false)?.State == "declined", "Decline");
        Check((await Post(submit, 2, build)).Contains("declined"), "Declined retry requeued");
        await Post(submit, 3, build);
        var canceled = store.Queue(false).Single().Number;
        await Post(withdraw, 3);
        Check(store.Decide(canceled, true) == null && (await Post(submit, 3, build)).Contains("withdrawn"),
              "Canceled shipment published");
        await Post(submit, 4, build);
        Check(store.Decide(store.Queue(false).Single().Number, true)?.Number == 1005, "Car number reused");
        Check((await Post(withdraw, 4)).Contains("withdrawn") && (await Post(withdraw, 4)).Contains("withdrawn"),
              "Withdrawal was not idempotent");
        Check(await client.GetFromJsonAsync<Totals>("/api/stats") == initial, "Withdrawal totals");
        await Post(submit, 5, build);
        await Post(submit, 6, build);
        await Post(submit, 7, build, 429);
        await Post(submit, 6, build);
        store.ExpirePending(DateTimeOffset.UtcNow.AddDays(15));
        Check(store.Queue(false).Count == 0 && (await Post(status, 5)).Contains("expired"), "Queue expiry");
        Console.WriteLine("Shipping, retry, review, privacy, limits, reporting and removal passed.");
    }
}
