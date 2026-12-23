using System.Text;
using System.Text.Json;
using Microsoft.Extensions.Caching.Memory;

namespace TaskbarExpress;

public static class Hub
{
    public const string Public = "https://blokaroka.com";
    public const string Staging = "https://staging.blokaroka.com";

    // Link previews are read by crawlers that don't execute JavaScript.
    // Never build absolute URLs from an untrusted incoming Host header.
    public static void Map(WebApplication app, TrainStore store)
    {
        var production = app.Environment.IsProduction();
        var origin = production ? Public : app.Environment.IsStaging() ? Staging : "http://127.0.0.1:5274";
        var template = File.ReadAllText(Path.Combine(app.Environment.WebRootPath, "index.html"));
        const string description = "Play with colorful bloks on your Windows desktop. Explore the community train and get Blokaroka, a free, open-source desktop toy.";
        Car? Find(long number) => number > 0 ? store.Browse(null, null, number, 1).SingleOrDefault() : null;

        // A visitor can reach the Store directly or via the train. Recognize
        // Silverware's catalog tags and the README without forwarding raw
        // query strings to Microsoft or storing referral data in a cookie.
        string StoreLink(HttpRequest request)
        {
            const string url = "https://apps.microsoft.com/detail/9n1chd6cdjdc";
            if (!production) return url;
            var tag = request.Query["t"].ToString();
            if (tag == "github") return url + "?cid=github";
            if (tag.StartsWith("swg-", StringComparison.Ordinal)) return url + "?cid=silverwaregames";
            return url + "?cid=blokaroka";
        }

        IResult Page(HttpRequest request, long? number)
        {
            Car? car = number.HasValue ? Find(number.Value) : null;
            bool missing = number.HasValue && car is null;
            var title = missing ? "Car unavailable · Blokaroka" : car is null
                ? "Blokaroka · Free open-source desktop toy for Windows"
                : $"Car #{number} · Taskbar Express · Blokaroka";
            var text = car is null ? description
                : $"See car #{number} on the Taskbar Express, a train of community creations built with Blokaroka on Windows.";
            var html = template.Replace("{{title}}", title)
                .Replace("{{analytics}}", production && !missing
                    ? """<script defer src="/analytics.js"></script>""" : "")
                .Replace("{{storeUrl}}", StoreLink(request))
                .Replace("{{description}}", text)
                .Replace("{{canonical}}", car is null ? origin + "/" : $"{origin}/train/{number}")
                .Replace("{{image}}", origin + (car is null ? "/brand/share.png" : $"/share/{number}.png"))
                .Replace("{{alt}}", car is null ? "Blokaroka duck riding the Taskbar Express" : $"Community creation on car #{number}")
                .Replace("{{robots}}", production && !missing ? "index,follow,max-image-preview:large" : "noindex,nofollow")
                .Replace("{{edition}}", production ? "Windows" : app.Environment.IsStaging() ? "Staging preview" : "Local preview")
                .Replace("{{reset}}", production ? "" : " This preview train may be reset.");
            return Results.Content(html, "text/html", Encoding.UTF8, missing ? 404 : 200);
        }
        app.MapGet("/", (HttpRequest request) => Page(request, null));
        app.MapGet("/train/{number:long}", (HttpRequest request, long number) => Page(request, number));
        app.MapGet("/robots.txt", () => Results.Text(production
            ? $"User-agent: *\nDisallow: /admin\nDisallow: /api/\nSitemap: {Public}/sitemap.xml\n"
            : "User-agent: *\nDisallow: /\n"));
        app.MapGet("/sitemap.xml", () => Results.Text(
            $"<urlset xmlns=\"http://www.sitemaps.org/schemas/sitemap/0.9\"><url><loc>{origin}/</loc></url></urlset>",
            "application/xml"));

        // Check visibility on every request, including cache hits. Never
        // render pending builds. A removed car loses its preview immediately.
        var previews = new MemoryCache(new MemoryCacheOptions { SizeLimit = 8 * 1024 * 1024 });
        app.Lifetime.ApplicationStopped.Register(previews.Dispose);
        app.MapGet("/share/{number:long}.png", (long number) =>
        {
            if (Find(number) is not Car car) return Results.NotFound();
            var bytes = previews.GetOrCreate(number, entry =>
            {
                var image = ShareCard.Draw(car.Cargo.GetProperty("pieces").Deserialize<int[][]>()!);
                entry.SetSize(image.Length).SetAbsoluteExpiration(TimeSpan.FromMinutes(10));
                return image;
            });
            return Results.Bytes(bytes!, "image/png");
        });
    }
}
