using Microsoft.AspNetCore.Connections.Features;
using System.Net.Sockets;
using System.Security.Cryptography;

namespace TaskbarExpress;

// Only the private operator socket can issue a code. Keep sign-ins out
// of the train database, its backups, URLs and browser storage scripts.
// Restarting the service also revokes every outstanding code and session.
public sealed class ReviewSessions(TimeProvider? clock = null)
{
    public static readonly TimeSpan Lifetime = TimeSpan.FromHours(12);
    private readonly TimeProvider time = clock ?? TimeProvider.System;
    private readonly Dictionary<string, DateTimeOffset> codes = [];
    private readonly Dictionary<string, DateTimeOffset> sessions = [];
    private readonly object gate = new();

    public string Issue()
    {
        lock (gate)
        {
            var now = time.GetUtcNow();
            foreach (var table in new[] { codes, sessions })
                foreach (var key in table.Where(pair => pair.Value <= now).Select(pair => pair.Key).ToArray())
                    table.Remove(key);

            string code = RandomNumberGenerator.GetHexString(20);
            codes[code] = now.AddMinutes(5);
            return code;
        }
    }

    public string? Exchange(string code)
    {
        lock (gate)
        {
            // Consume and exchange under the same lock. Two browser tabs
            // cannot both sign in with one code.
            var now = time.GetUtcNow();
            if (!codes.Remove(code, out var expires) || expires <= now)
                return null;
            string session = RandomNumberGenerator.GetHexString(64);
            sessions[session] = now + Lifetime;
            return session;
        }
    }

    public bool Active(string session)
    {
        lock (gate)
            return sessions.TryGetValue(session, out var expires) && expires > time.GetUtcNow();
    }

    public void Revoke(string session)
    {
        lock (gate)
            sessions.Remove(session);
    }
}

public static class AdminApi
{
    private const string Cookie = "__Host-BlokarokaReview";
    private const string Origin = "https://staging.blokaroka.com";
    private const int PageSize = 6;

    public static void Map(WebApplication app, TrainStore store, ReviewSessions sessions)
    {
        var limits = new RequestLimits();
        app.Lifetime.ApplicationStopped.Register(limits.Dispose);

        app.MapPost("/local/review-code", (HttpRequest request) =>
        {
            var transport = request.HttpContext.Features.Get<IConnectionSocketFeature>();
            if (transport?.Socket.AddressFamily != AddressFamily.Unix || request.Headers.ContainsKey("Origin"))
                return Results.NotFound();
            return Results.Text(sessions.Issue());
        });

        // This is only the sign-in shell. Private builds are fetched after
        // authentication and are never embedded in a static page.
        app.MapGet("/admin", (IWebHostEnvironment env) =>
            Results.File(Path.Combine(env.WebRootPath, "admin.html"), "text/html"));

        var api = app.MapGroup("/admin/api");
        api.AddEndpointFilter(async (context, next) =>
        {
            var request = context.HttpContext.Request;
            // Require a non-simple request and the exact staging origin on
            // writes. This also rejects forms posted from sibling sites.
            if (request.Headers["X-Blokaroka-Review"] != "1" ||
                (request.Headers.TryGetValue("Sec-Fetch-Site", out var site) && site != "same-origin") ||
                (HttpMethods.IsPost(request.Method) && request.Headers.Origin != Origin))
                return Results.StatusCode(403);
            return await next(context);
        });

        var options = new CookieOptions
        {
            Secure = true, HttpOnly = true, SameSite = SameSiteMode.Strict,
            Path = "/", MaxAge = ReviewSessions.Lifetime
        };
        api.MapPost("/login", (HttpRequest request, HttpResponse response) =>
        {
            if (!limits.Take(RequestLimits.Source(app, request), 10, TimeSpan.FromMinutes(5)))
                return Results.StatusCode(429);
            string code = request.Headers["X-Review-Code"].ToString().Trim().ToUpperInvariant();
            if (code.Length != 20 || sessions.Exchange(code) is not string session)
                return Results.Unauthorized();

            sessions.Revoke(request.Cookies[Cookie] ?? "");
            response.Cookies.Append(Cookie, session, options);
            return Results.NoContent();
        });

        // Keep the login exception above the protected group. Every queue
        // read and decision below it must validate the server-side session.
        var desk = api.MapGroup("");
        desk.AddEndpointFilter(async (context, next) =>
        {
            var session = context.HttpContext.Request.Cookies[Cookie] ?? "";
            if (!sessions.Active(session))
                return Results.Unauthorized();
            return await next(context);
        });

        desk.MapPost("/logout", (HttpRequest request, HttpResponse response) =>
        {
            sessions.Revoke(request.Cookies[Cookie]!);
            response.Cookies.Delete(Cookie, options);
            return Results.NoContent();
        });

        desk.MapGet("/queue", (bool reports = false, int skip = 0) =>
        {
            if (skip < 0) return Results.BadRequest();
            var items = store.Queue(reports, PageSize + 1, skip);
            return Results.Ok(new { items = items.Take(PageSize), more = items.Count > PageSize,
                previous = Math.Max(0, skip - PageSize) });
        });

        desk.MapGet("/cars/{number:long}", (long number) =>
        {
            if (number <= 0) return Results.BadRequest();
            var cars = store.Browse(null, null, number, 1);
            return Results.Ok(new { items = cars.Select(car => new
                { car.Number, car.Cargo, received = car.PublishedAt }) });
        });

        // Use separate paths for private submission IDs and public car
        // numbers. A stale tab can never approve or remove a replacement.
        desk.MapPost("/submissions/{id:long}/{action}", (long id, string action) =>
        {
            if (id <= 0 || action is not ("approve" or "decline"))
                return Results.BadRequest();
            var result = store.Decide(id, action == "approve");
            return result is null ? Results.Conflict() : Results.Ok(result);
        });

        desk.MapPost("/cars/{number:long}/{action}", (long number, string action) =>
        {
            if (number <= 0 || action is not ("dismiss" or "remove"))
                return Results.BadRequest();
            bool changed = action == "remove" ? store.Remove(number) : store.DismissReports(number);
            return changed ? Results.NoContent() : Results.Conflict();
        });
    }
}
