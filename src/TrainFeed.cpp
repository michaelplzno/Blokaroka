#define NOMINMAX
#include "TrainFeed.h"
#include "TrainCar.h"
#include "resource.h"

// The SDK needs Windows types before bcrypt.h.
#include <windows.h>

#include <algorithm>
#include <bcrypt.h>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <shlobj.h>
#include <winhttp.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace Train
{
namespace
{
using namespace winrt::Windows::Data::Json;
constexpr size_t MaxBytes = 64 * 1024;
constexpr int MaxCars = 5;

// Parsing on the worker keeps both WinRT and untrusted JSON out of the
// renderer. Check ranges before narrowing doubles or using grid indices.
Number Integer(double value, Number upper)
{
    if (!(value >= 0 && value <= upper && value == std::floor(value)))
        throw winrt::hresult_invalid_argument();
    return static_cast<Number>(value);
}

bool ReadCargo(JsonObject const &cargo, Car &car)
{
    if (cargo.Size() != 2 || cargo.GetNamedNumber(L"version") != 1)
        return false;
    auto pieces = cargo.GetNamedArray(L"pieces");
    constexpr int width = TrainCar::MaxWidth, height = TrainCar::MaxHeight;
    if (!pieces.Size() || pieces.Size() > width * height)
        return false;

    // Each occupied cell points to its piece. A snap can only point up
    // into a row already read. A side-by-side seam is never a connection.
    int owner[height][width]{};
    std::vector<std::vector<int>> links(pieces.Size());
    int previous = -1;
    bool touchesLeft = false;
    for (const auto &value : pieces)
    {
        auto row = value.GetArray();
        if (row.Size() != 5)
            return false;
        auto field = [&](unsigned index, int maximum) {
            return static_cast<int>(Integer(row.GetNumberAt(index), maximum));
        };
        const int x = field(0, width - 1), y = field(1, height - 1);
        const int span = field(2, 4),
                  color = field(3, TrainCar::ColorCount - 1);
        const int above = field(4, 15);
        if ((span != 1 && span != 2 && span != 4) || x + span > width ||
            above >= (1 << span) || y * width + x <= previous)
            return false;

        previous = y * width + x;
        touchesLeft |= x == 0;
        const int id = static_cast<int>(car.pieces.size());
        for (int dx = 0; dx < span; ++dx)
        {
            if (owner[y][x + dx])
                return false;
            owner[y][x + dx] = id + 1;
            if (above & (1 << dx))
            {
                if (y == 0 || !owner[y - 1][x + dx])
                    return false;
                const int other = owner[y - 1][x + dx] - 1;
                links[id].push_back(other);
                links[other].push_back(id);
            }
        }
        car.pieces.push_back({x, y, span, color, above});
        car.width = std::max(car.width, x + span);
        car.height = std::max(car.height, y + 1);
    }
    if (!touchesLeft || car.pieces.front().y != 0)
        return false;

    // A bridge can connect two columns from either above or below.
    std::vector<int> pending{0};
    std::vector<bool> reached(links.size());
    reached[0] = true;
    for (size_t i = 0; i < pending.size(); ++i)
        for (int other : links[pending[i]])
            if (!reached[other])
            {
                reached[other] = true;
                pending.push_back(other);
            }
    return pending.size() == links.size();
}

using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

// The signal checks public arrivals. Sending a build still requires a
// deliberate drop, and offline sessions never start a signal check.
enum class Destination
{
    Community,
    Staging,
    StagingReadOnly,
    Local,
    Offline
};

Destination DestinationForSession()
{
    wchar_t mode[32]{};
    const auto length =
        GetEnvironmentVariableW(L"BLOKAROKA_TRAIN", mode, ARRAYSIZE(mode));
    if (!length)
        return Destination::Community;
    if (length >= ARRAYSIZE(mode))
        return Destination::Offline;
    if (wcscmp(mode, L"staging-share") == 0)
        return Destination::Staging;
    if (wcscmp(mode, L"staging") == 0)
        return Destination::StagingReadOnly;
    if (wcscmp(mode, L"local") == 0)
        return Destination::Local;
    // Typos must never accidentally opt a test build into publishing.
    return Destination::Offline;
}

// Only the deliberate public drop carries a ticket. A practice ride
// must never fall through to either the public or the local dock.
bool Request(const std::wstring &path, std::string &body,
             const std::string *cargo = nullptr, const std::string &ticket = {})
{
    const auto destination = DestinationForSession();
    if (destination == Destination::Offline)
        return false;
    const bool sharing = destination == Destination::Community ||
                         destination == Destination::Staging;
    const bool https = destination != Destination::Local;
    if (!ticket.empty() && (!sharing || path != L"/api/shipments"))
        return false;
    if (https && cargo && ticket.empty())
        return false;
    const auto address = destination == Destination::Community
                             ? L"blokaroka.com"
                         : https ? L"staging.blokaroka.com"
                                 : L"127.0.0.1";
    const INTERNET_PORT port = https ? INTERNET_DEFAULT_HTTPS_PORT : 5274;
    Handle session(WinHttpOpen(L"Blokaroka/TaskbarExpress",
                               WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr,
                               0),
                   WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 1000, 1000, 1500, 1500))
        return false;
    Handle host(WinHttpConnect(session.get(), address, port, 0),
                WinHttpCloseHandle);
    if (!host)
        return false;
    Handle request(WinHttpOpenRequest(host.get(), cargo ? L"POST" : L"GET",
                                      path.c_str(), nullptr, nullptr, nullptr,
                                      WINHTTP_FLAG_REFRESH |
                                          (https ? WINHTTP_FLAG_SECURE : 0)),
                   WinHttpCloseHandle);
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES |
                     WINHTTP_DISABLE_AUTHENTICATION;
    std::wstring headers =
        cargo ? L"Content-Type: application/json\r\nX-Blokaroka-Dock: 1\r\n"
              : L"Cache-Control: no-cache\r\n";
    if (!ticket.empty())
        headers = L"Content-Type: application/json\r\nX-Blokaroka: "
                  L"1\r\nX-Train-Ticket: " +
                  std::wstring(ticket.begin(), ticket.end()) + L"\r\n";
    const DWORD length = cargo ? static_cast<DWORD>(cargo->size()) : 0;
    if (!request ||
        !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE,
                          &disabled, sizeof(disabled)) ||
        !WinHttpSendRequest(request.get(), headers.c_str(), -1,
                            cargo ? const_cast<char *>(cargo->data()) : nullptr,
                            length, length, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr))
        return false;

    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(),
                             WINHTTP_QUERY_STATUS_CODE |
                                 WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &status, &size, nullptr))
        return false;
    // Empty, removed and rejected responses never substitute demo cars.
    if (status != 200)
        return true;

    const auto deadline = GetTickCount64() + 3000;
    char buffer[4096];
    DWORD read;
    while (GetTickCount64() < deadline &&
           WinHttpReadData(request.get(), buffer, sizeof(buffer), &read))
    {
        if (!read)
            return true;
        if (body.size() + read > MaxBytes)
        {
            body.clear();
            return true;
        }
        body.append(buffer, read);
    }
    return false;
}

} // namespace

Feed Samples()
{
    Feed result;
    result.samples = true;
    for (int id : {IDR_ROCKET, IDR_DUCK, IDR_OVERHANG})
    {
        HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id),
                                       MAKEINTRESOURCEW(10)); // RCDATA
        if (!resource)
            continue;
        auto *bytes = static_cast<const char *>(
            LockResource(LoadResource(nullptr, resource)));
        if (!bytes)
            continue;
        const std::string json(bytes, SizeofResource(nullptr, resource));
        Car car{}; // Samples have no public number.
        if (ReadCargo(JsonObject::Parse(winrt::to_hstring(json)), car))
            result.cars.push_back(std::move(car));
    }
    return result;
}
Feed Decode(const std::string &json, Number start)
{
    Feed result;
    if (json.empty() || json.size() > MaxBytes)
        return result;
    JsonArray rows;
    if (!JsonArray::TryParse(winrt::to_hstring(json), rows) || rows.Size() > 9)
        return result;
    for (const auto &value : rows)
    {
        try
        {
            auto row = value.GetObject();
            Car car{};
            car.number = Integer(row.GetNamedNumber(L"number"), MaxNumber);
            if (!car.number || car.number < start ||
                (!result.cars.empty() &&
                 car.number <= result.cars.back().number))
                continue;
            // Publication date is not an expiration. Permanent builds may
            // be years old. Only an explicit expiry can retire one early.
            if (row.HasKey(L"expiresAtUnix") &&
                Integer(row.GetNamedNumber(L"expiresAtUnix"), MaxNumber) <=
                    std::time(nullptr))
                continue;
            if (ReadCargo(row.GetNamedObject(L"cargo"), car))
                result.cars.push_back(std::move(car));
            if (result.cars.size() == MaxCars)
                break;
        }
        catch (const winrt::hresult_error &)
        {
            // Skip only the malformed car, keeping its valid neighbors.
        }
    }
    if (start && !result.cars.empty() && result.cars.front().number != start)
        result.cars.clear();
    return result;
}

struct Apartment
{
    Apartment()
    {
        winrt::init_apartment();
    }
    ~Apartment()
    {
        winrt::uninit_apartment();
    }
};

bool Sharing()
{
    const auto destination = DestinationForSession();
    return destination == Destination::Community ||
           destination == Destination::Staging;
}

static std::wstring LocalFolder()
{
    wchar_t local[MAX_PATH]{};
    if (FAILED(
            SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local)))
        return {};
    return std::wstring(local) + L"\\Blokaroka";
}

std::wstring TicketFolder()
{
    const auto folder = LocalFolder();
    return folder.empty() ? folder : folder + L"\\TrainTickets";
}

// Test trains have independent car numbers. Keep each signal's history
// separate from the public train and the cloud-synced layout.
std::wstring SignalFile()
{
    const auto folder = LocalFolder();
    const auto destination = DestinationForSession();
    if (folder.empty() || destination == Destination::Offline)
        return {};
    if (destination == Destination::Community)
        return folder + L"\\signal.txt";
    if (destination == Destination::Local)
        return folder + L"\\signal-local.txt";
    return folder + L"\\signal-staging.txt";
}

// Save the exact load before sending anything. This is independent of both
// the desktop layout and Steam Cloud. No token appears in the filename.
static std::string WriteTicket(const std::string &cargo)
{
    const auto folder = TicketFolder();
    if (folder.empty())
        return {};
    std::filesystem::create_directories(folder);
    unsigned char random[32]{};
    if (BCryptGenRandom(nullptr, random, sizeof(random),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return {};
    std::string ticket;
    constexpr char hex[] = "0123456789abcdef";
    for (auto byte : random)
    {
        ticket += hex[byte >> 4];
        ticket += hex[byte & 15];
    }
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t name[96]{};
    swprintf_s(name, L"\\Train-%04u%02u%02u-%02u%02u%02u-%03u.blokticket",
               now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
               now.wSecond, now.wMilliseconds);
    const auto path = folder + name;
    const std::string host = DestinationForSession() == Destination::Community
                                 ? "blokaroka.com"
                                 : "staging.blokaroka.com";
    const auto data = "{\"train\":\"" + host + "\",\"ticket\":\"" + ticket +
                      "\",\"cargo\":" + cargo + "}";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    DWORD written{};
    const bool saved =
        WriteFile(file, data.data(), DWORD(data.size()), &written, nullptr) &&
        written == data.size() && FlushFileBuffers(file);
    CloseHandle(file);
    return saved ? ticket : std::string{};
}

Feed Submit(std::string cargo)
{
    Apartment apartment;
    Car car{};
    if (!Sharing() ||
        !ReadCargo(JsonObject::Parse(winrt::to_hstring(cargo)), car))
        return {};
    const auto ticket = WriteTicket(cargo);
    std::string body;
    JsonObject reply;
    if (ticket.empty() || !Request(L"/api/shipments", body, &cargo, ticket) ||
        !JsonObject::TryParse(winrt::to_hstring(body), reply) ||
        reply.GetNamedString(L"receipt") != winrt::to_hstring(ticket) ||
        reply.GetNamedString(L"state") != L"pending")
        return {};
    Feed departure;
    departure.pending = true;
    departure.cars.push_back(std::move(car));
    return departure;
}

// A ticket also holds the player's original construction. This trip
// stays local and works after a decline, server outage or relaunch.
Feed Recover(std::wstring file)
{
    Apartment apartment;
    std::ifstream input(std::filesystem::path(file), std::ios::binary);
    char bytes[9217]{};
    input.read(bytes, sizeof(bytes));
    JsonObject data;
    if (!input.eof() ||
        !JsonObject::TryParse(
            winrt::to_hstring(std::string(bytes, size_t(input.gcount()))),
            data))
        return {};
    Feed saved;
    Car car{};
    if (ReadCargo(data.GetNamedObject(L"cargo"), car))
        saved.cars.push_back(std::move(car));
    return saved;
}

Feed Ship(std::string cargo)
{
    Apartment apartment;
    Car car{};
    if (!ReadCargo(JsonObject::Parse(winrt::to_hstring(cargo)), car))
        return {};

    std::string body;
    if (Request(L"/local/dock", body, &cargo))
    {
        // Only retire the desktop build for a matching numbered receipt.
        auto receipt = Decode(body, 0);
        if (receipt.cars.size() != 1 ||
            receipt.cars.front().pieces != car.pieces)
            return {};
        return receipt;
    }

    // Play offline too. Give this unnumbered car a ride on this PC only.
    // Never queue an automatic retry after a timeout.
    Feed local;
    local.samples = true;
    local.cars.push_back(std::move(car));
    return local;
}

Number LatestCar(Number after)
{
    Apartment apartment;
    const std::wstring latest = L"/api/train?limit=1";
    std::string body;
    // On a quiet train the reply is just []. The 'after' page starts
    // with the *oldest* new car, so jump straight to the end on a hit.
    if (after > 0)
    {
        if (!Request(latest + L"&after=" + std::to_wstring(after), body) ||
            body.empty())
            return Unavailable;
        if (body == "[]")
            return after;
        body.clear();
    }
    if (!Request(latest, body))
        return Unavailable;
    if (body == "[]")
        return 0;
    const auto feed = Decode(body, 0);
    return feed.cars.size() == 1 ? feed.cars.front().number : Unavailable;
}

Feed Fetch(Number start, Number before)
{
    Apartment apartment;
    // An around page of nine contains at most four cars after the target.
    std::wstring path =
        start ? L"/api/train?limit=9&around=" + std::to_wstring(start)
              : L"/api/train?limit=5";
    if (before)
        path += L"&before=" + std::to_wstring(before);
    std::string body;
    if (!Request(path, body))
        return start || before ? Feed{} : Samples();
    return Decode(body, start);
}
} // namespace Train
