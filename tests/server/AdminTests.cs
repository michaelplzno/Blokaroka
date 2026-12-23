using TaskbarExpress;
using System.Net;
using System.Text.Json;

sealed class ReviewClock : TimeProvider
{
    public DateTimeOffset Now = DateTimeOffset.UtcNow;
    public override DateTimeOffset GetUtcNow() => Now;
}

static class AdminTests
{
    public static async Task Run(HttpClient client, TrainStore store, ReviewSessions sessions,
        ReviewClock clock, Cargo cargo)
    {
        const string origin = "https://staging.blokaroka.com";
        string? cookie = null;

        async Task<HttpResponseMessage> Call(string path, int expected = 200, string? code = null,
            bool header = true, string source = origin)
        {
            var read = path.StartsWith("queue") || (path.StartsWith("cars/") && path.Count(c => c == '/') == 1);
            var method = read ? HttpMethod.Get : HttpMethod.Post;
            using var request = new HttpRequestMessage(method, "/admin/api/" + path);
            if (header) request.Headers.Add("X-Blokaroka-Review", "1");
            request.Headers.Add("Origin", source);
            if (cookie != null) request.Headers.Add("Cookie", cookie);
            if (code != null) request.Headers.Add("X-Review-Code", code);
            var response = await client.SendAsync(request);
            if ((int)response.StatusCode != expected)
                throw new Exception($"Review {path} returned {response.StatusCode}, expected {expected}");
            return response;
        }

        async Task<string> Login(string code)
        {
            using var response = await Call("login", 204, code);
            var value = response.Headers.GetValues("Set-Cookie").Single();
            foreach (var flag in new[] { "__Host-", "secure", "httponly", "samesite=strict", "path=/" })
                if (!value.Contains(flag, StringComparison.OrdinalIgnoreCase))
                    throw new Exception("Missing review cookie protection");
            return value.Split(';')[0];
        }

        if ((await client.PostAsync("/local/review-code", null)).StatusCode != HttpStatusCode.NotFound)
            throw new Exception("Issued a code over TCP");
        await Call("queue", 401);
        await Call("cars/1", 401);
        await Call("submissions/1/approve", 401);
        await Call("cars/1/remove", 401);
        var expired = sessions.Issue();
        clock.Now = clock.Now.AddMinutes(5);
        await Call("login", 401, expired);
        var code = sessions.Issue();
        await Call("login", 403, code, source: "https://example.org");
        cookie = await Login(code);
        await Call("login", 401, code);
        await Call("queue", 403, header: false);

        var before = store.Stats(DateTimeOffset.UtcNow);
        var tickets = Enumerable.Range(1, 7).Select(_ => Guid.NewGuid().ToString("N")).ToArray();
        foreach (var key in tickets) store.Submit(key, cargo, () => true);
        var page = await (await Call("queue")).Content.ReadAsStringAsync();
        using var json = JsonDocument.Parse(page);
        var rows = json.RootElement.GetProperty("items");
        if (rows.GetArrayLength() != 6 || !json.RootElement.GetProperty("more").GetBoolean() ||
            tickets.Any(page.Contains) || !rows[0].GetProperty("cargo").TryGetProperty("pieces", out _))
            throw new Exception("Invalid review queue");
        await Call("queue?skip=6");
        var id = rows[0].GetProperty("number").GetInt64();
        string approve = $"submissions/{id}/approve";
        await Call(approve, 403, source: "https://example.org");
        await Call(approve, 403, header: false);
        var result = await (await Call(approve)).Content.ReadFromJsonAsync<Shipment>();
        await Call(approve, 409);
        long number = result!.Number!.Value;
        if (!(await (await Call($"cars/{number}")).Content.ReadAsStringAsync()).Contains("pieces"))
            throw new Exception("Missing public preview");
        store.Report(number, "spam");
        if (!(await (await Call("queue?reports=true")).Content.ReadAsStringAsync()).Contains("spam"))
            throw new Exception("Missing report");
        await Call($"cars/{number}/dismiss", 204);
        await Call($"cars/{number}/remove", 204);
        await Call($"cars/{number}/remove", 409);
        await Call($"submissions/{id+1}/decline");
        if (store.Status(tickets[1])?.State != "declined" || store.Stats(DateTimeOffset.UtcNow) != before)
            throw new Exception("Unexpected decision");
        foreach (var key in tickets.Skip(2)) store.Withdraw(key);

        await Call("logout", 204);
        await Call("queue", 401);
        cookie = await Login(sessions.Issue());
        clock.Now += ReviewSessions.Lifetime;
        await Call("queue", 401);
        for (int i = 0; i < 6; i++) await Call("login", 401, "bad-code");
        await Call("login", 429, "bad-code");
        Console.WriteLine("Review access, expiry, pagination, decisions and reports passed.");
    }
}
