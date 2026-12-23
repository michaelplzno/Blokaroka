namespace TaskbarExpress;

// Reviewers use the host's existing SSH and service-account permissions.
// There is no moderator token, password or review action in the web bundle.
public static class Review
{
    private static readonly string[] Palette =
    [
        "f2f3f2","c4281b","f5cd2f","4b974a","0d69ab",
        "fee9f3","eea6c9","d67297","aa5a7f",
        "bee5e3","76ced7","3cbada","2d85bd",
        "c7fb9b","91d955","66b231","41831c"
    ];

    public static int Run(TrainStore store, string action, string? value)
    {
        store.ExpirePending(DateTimeOffset.UtcNow);
        if (action is "queue" or "reports")
        {
            var items = store.Queue(action == "reports");
            Console.WriteLine($"{items.Count} item(s)");
            foreach (var item in items)
            {
                Console.WriteLine($"{(action == "reports" ? "Car" : "Submission")} #{item.Number} · {item.Reason}");
                Preview(item.Cargo);
            }
            return 0;
        }

        if (long.TryParse(value, out long number) && number > 0)
        {
            if (action is "approve" or "decline" && store.Decide(number, action == "approve") is Shipment result)
            {
                Console.WriteLine($"{result.State} {result.Link}");
                return 0;
            }
            if ((action == "remove" && store.Remove(number)) ||
                (action == "dismiss" && store.DismissReports(number)))
            {
                Console.WriteLine($"{action} completed for car #{number}");
                return 0;
            }
        }
        Console.Error.WriteLine("No matching item. Use --Review queue|reports or --Review approve|decline|remove|dismiss --Number N.");
        return 1;
    }

    private static void Preview(Cargo build)
    {
        foreach (var row in build.Pieces.GroupBy(piece => piece[1]))
        {
            int col = 0;
            foreach (var piece in row)
            {
                Console.Write(new string(' ', 2 * (piece[0] - col)));
                var rgb = Convert.FromHexString(Palette[piece[3]]);
                Console.Write($"\x1b[48;2;{rgb[0]};{rgb[1]};{rgb[2]}m\x1b[30m");
                Console.Write($"[{new string(' ', 2 * piece[2] - 2)}]\x1b[0m");
                col = piece[0] + piece[2];
            }
            Console.WriteLine();
        }
    }
}
