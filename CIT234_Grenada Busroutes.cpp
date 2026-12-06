// ============================================================
// CIT234  GRENADA BUS PLATFORM  -  INTERACTIVE CONSOLE EDITION
//
// A full-screen, arrow-key driven console UI for the original
// "SIMPLE VERSION" bus demo.  Plain C++98, no extra libraries
// (Windows console API is used only for colour and sizing).
//
// Three data structures:
//   1. GRAPH      - each route is an ordered list of stops
//   2. HASH TABLE - stops stored and found by name
//   3. QUEUE      - FIFO order of buses at a terminal
//
// Compile in Dev-C++:  open this file, press F11.
//
// Controls: UP/DOWN move, ENTER selects, ESC goes back.
//           A / D / P / S drive the bus queues.
//           Just start typing to search for a stop.
//
// FILE MAP
//   Text helpers      - tiny string utilities (padding, trimming, etc.)
//   Console layer     - colours, keyboard reading, screen size
//   BUS TYPES         - the fleet: each route is worked by a bus type
//   GRAPH             - data structure 1: routes and their stops
//   HASH TABLE        - data structure 2: stop name -> route list
//   QUEUE             - data structure 3: buses waiting at a terminal
//   Demo data         - the 10 stops, 3 routes, 4 terminals, 3 bus types
//   Drawing helpers   - boxes, rows, header, footer and status line
//   Screens           - main menu, route map, route/stop search,
//                       terminal queues, statistics
//   main()            - build the demo, run the menu, shut down
// ============================================================

#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <cctype>
#include <cstdlib>
#include <algorithm>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <conio.h>
#else
#  include <unistd.h>
#  include <termios.h>
#endif

using namespace std;

// ------------------------------------------------------------
// Small text helpers
//
// All screen drawing is done with plain strings.  These helpers
// keep text the exact width we ask for, which is what keeps the
// box borders lined up in every terminal size.
// ------------------------------------------------------------

// C++98 has no std::to_string, so numbers are converted here.
static string intToStr(int value) {
    ostringstream out;
    out << value;
    return out.str();
}

// Used so "Grand Anse" and "grand anse" are treated the same.
static string lowerCase(string s) {
    for (int i = 0; i < (int)s.size(); i++) {
        s[i] = (char)tolower((unsigned char)s[i]);
    }
    return s;
}

// Repeats a piece of text, e.g. repeatStr("-", 20) draws a rule.
static string repeatStr(const string& unit, int count) {
    string result;
    for (int i = 0; i < count; i++) result += unit;
    return result;
}

// Shortcut for a run of spaces.
static string spaces(int count) {
    if (count < 0) count = 0;
    return repeatStr(" ", count);
}

// Cuts text down to "width" characters, adding "..." if it had to cut.
static string truncateTo(const string& text, int width) {
    if (width <= 0) return string();
    if ((int)text.size() <= width) return text;
    if (width <= 3) return text.substr(0, width);
    return text.substr(0, width - 3) + "...";
}

// Makes text exactly "width" characters: cuts it if too long, pads it
// with spaces if too short.  This is the workhorse for box alignment.
static string fitTo(const string& text, int width) {
    string result = truncateTo(text, width);
    if ((int)result.size() < width) result += spaces(width - (int)result.size());
    return result;
}

// Pads both sides so the text sits in the middle of the field.
static string centerIn(const string& text, int width) {
    string cut = truncateTo(text, width);
    int gap = width - (int)cut.size();
    int left = gap / 2;
    int right = gap - left;
    return spaces(left) + cut + spaces(right);
}

// ------------------------------------------------------------
// Console layer (colour, keyboard, screen)
// ------------------------------------------------------------

namespace ui {

// Colour values are exactly the Windows console attribute numbers:
// low nibble = text colour, high nibble = background colour.
// On Linux they are translated to ANSI codes inside setColor().
enum {
    C_DEFAULT = 7,
    C_MUTED   = 8,
    C_BLUE    = 9,
    C_GREEN   = 10,
    C_CYAN    = 11,
    C_RED     = 12,
    C_MAGENTA = 13,
    C_YELLOW  = 14,
    C_WHITE   = 15,
    C_BORDER  = 8,
    C_SELECT  = 31          // bright white text on a blue background
};

// Arrow keys are not normal characters, so they get numbers above
// 1000.  That way they can never clash with a character the user types.
enum {
    KEY_UP        = 1001,
    KEY_DOWN      = 1002,
    KEY_LEFT      = 1003,
    KEY_RIGHT     = 1004,
    KEY_ESCAPE    = 27,
    KEY_ENTER     = 13,
    KEY_BACKSPACE = 8
};

// The eight pieces needed to draw boxes:
//   tl/tr/bl/br = top-left, top-right, bottom-left, bottom-right corners
//   h           = horizontal edge        v = vertical edge
//   ml/mr       = middle-left / middle-right joints (used for separators)
// They are filled in by initBox() with either line-drawing characters
// or plain ASCII, depending on what the console can display.
struct BoxChars {
    string tl, tr, bl, br, h, v, ml, mr;
};

static BoxChars box;

#ifdef _WIN32
static HANDLE outHandle() {
    return GetStdHandle(STD_OUTPUT_HANDLE);
}
#endif

// Current usable width of the console window, in characters.
// COLUMNS is an optional override (useful for testing at set widths);
// otherwise the window size is read from Windows.
static int width() {
    const char* cols = getenv("COLUMNS");
    if (cols != NULL) {
        int forced = atoi(cols);
        if (forced >= 40) return forced;
    }
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(outHandle(), &info)) {
        int w = info.srWindow.Right - info.srWindow.Left + 1;
        if (w > 0) return w;
    }
    return 80;
#else
    return 100;
#endif
}

// Width of the whole box, including its two side borders.
// It never gets wider than 96 characters, even in a huge window,
// so the interface stays readable on wide screens.
static int contentWidth() {
    int w = width() - 2;
    if (w > 96) w = 96;
    if (w < 44) w = 44;
    return w;
}

// Number of blank columns on the left, used to centre the whole UI.
static int margin() {
    int m = (width() - contentWidth()) / 2;
    if (m < 0) m = 0;
    return m;
}

// Changes the text colour.  cout is flushed first so that already-
// printed text keeps its old colour instead of being recoloured.
static void setColor(int color) {
#ifdef _WIN32
    cout.flush();
    SetConsoleTextAttribute(outHandle(), (WORD)color);
#else
    const char* code = "\033[0m";
    switch (color) {
        case C_MUTED:  code = "\033[90m"; break;
        case C_BLUE:   code = "\033[94m"; break;
        case C_GREEN:  code = "\033[92m"; break;
        case C_CYAN:   code = "\033[96m"; break;
        case C_RED:    code = "\033[91m"; break;
        case C_MAGENTA:code = "\033[95m"; break;
        case C_YELLOW: code = "\033[93m"; break;
        case C_WHITE:  code = "\033[97m"; break;
        case C_SELECT: code = "\033[97;44m"; break;
        default:       code = "\033[0m"; break;
    }
    cout << code;
#endif
}

// Chooses the box-drawing characters.
// Code pages 437/850/852/865/866 contain the classic double-line box
// characters, so we use their single-byte codes (C9, BB, ...).
// Any other code page (for example UTF-8) falls back to + - |, which
// look fine and can never turn into garbage symbols.
static void initBox() {
#ifdef _WIN32
    UINT cp = GetConsoleOutputCP();
    bool oem = (cp == 437 || cp == 850 || cp == 852 || cp == 865 || cp == 866);
#else
    bool oem = false;
#endif
    if (oem) {
        box.tl = "\xC9"; box.tr = "\xBB"; box.bl = "\xC8"; box.br = "\xBC";
        box.h  = "\xCD"; box.v  = "\xBA"; box.ml = "\xCC"; box.mr = "\xB9";
    } else {
        box.tl = "+"; box.tr = "+"; box.bl = "+"; box.br = "+";
        box.h  = "-"; box.v  = "|"; box.ml = "+"; box.mr = "+";
    }
}

// Clears only the visible part of the window and puts the cursor back
// at the top-left.  Using the console API (instead of system("cls"))
// avoids a visible flash every time a screen is redrawn.
static void clear() {
#ifdef _WIN32
    HANDLE h = outHandle();
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(h, &info)) return;
    int w = info.srWindow.Right - info.srWindow.Left + 1;
    int hgt = info.srWindow.Bottom - info.srWindow.Top + 1;
    COORD origin;
    origin.X = 0;
    origin.Y = info.srWindow.Top;
    DWORD cells = (DWORD)(w * hgt);
    DWORD written = 0;
    FillConsoleOutputCharacterA(h, ' ', cells, origin, &written);
    FillConsoleOutputAttribute(h, C_DEFAULT, cells, origin, &written);
    SetConsoleCursorPosition(h, origin);
#else
    cout << "\033[2J\033[H";
#endif
    setColor(C_DEFAULT);
}

// Short pause used by the queue animations.
static void sleepMs(int milliseconds) {
#ifdef _WIN32
    Sleep((DWORD)milliseconds);
#else
    usleep((useconds_t)milliseconds * 1000);
#endif
}

// One-time setup before the first screen is drawn:
//   1. pick box characters,
//   2. make the console about 100 x 38 characters (best effort),
//   3. hide the blinking cursor,
//   4. on Linux, switch the terminal to raw single-key input.
static void begin() {
    initBox();
#ifdef _WIN32
    HANDLE h = outHandle();
    SetConsoleTitleA("Grenada Bus Platform - CIT234");
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(h, &info)) {
        int winW = info.srWindow.Right - info.srWindow.Left + 1;
        int bufW = winW > 100 ? winW : 100;
        int bufH = info.dwSize.Y > 300 ? info.dwSize.Y : 300;
        COORD size;
        size.X = (SHORT)bufW;
        size.Y = (SHORT)bufH;
        SetConsoleScreenBufferSize(h, size);
        int targetW = bufW > 100 ? 100 : bufW;
        int targetH = bufH > 38 ? 38 : bufH;
        SMALL_RECT rect;
        rect.Left = 0; rect.Top = 0;
        rect.Right = (SHORT)(targetW - 1);
        rect.Bottom = (SHORT)(targetH - 1);
        SetConsoleWindowInfo(h, TRUE, &rect);
    }
    CONSOLE_CURSOR_INFO cursor;
    if (GetConsoleCursorInfo(h, &cursor)) {
        cursor.bVisible = FALSE;
        SetConsoleCursorInfo(h, &cursor);
    }
#else
    cout << "\033[?25l";
    struct termios raw;
    if (tcgetattr(STDIN_FILENO, &raw) == 0) {
        raw.c_lflag &= ~(ICANON | ECHO);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }
#endif
    clear();
}

// Puts the console back the way we found it: normal colours,
// visible cursor, and cooked (line-based) input on Linux.
static void end() {
    setColor(C_DEFAULT);
#ifdef _WIN32
    HANDLE h = outHandle();
    CONSOLE_CURSOR_INFO cursor;
    if (GetConsoleCursorInfo(h, &cursor)) {
        cursor.bVisible = TRUE;
        SetConsoleCursorInfo(h, &cursor);
    }
#else
    cout << "\033[?25h\033[0m";
    struct termios normal;
    if (tcgetattr(STDIN_FILENO, &normal) == 0) {
        normal.c_lflag |= (ICANON | ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &normal);
    }
#endif
}

// Waits for one key press and returns it.
// Windows arrow keys arrive as two codes (0 or 224, then 72/80/75/77),
// which are translated into our KEY_UP / KEY_DOWN / ... constants.
// Typed characters are returned as their normal ASCII value.
static int readKey() {
#ifdef _WIN32
    int c = _getch();
    if (c == 0 || c == 224) {
        int c2 = _getch();
        if (c2 == 72) return KEY_UP;
        if (c2 == 80) return KEY_DOWN;
        if (c2 == 75) return KEY_LEFT;
        if (c2 == 77) return KEY_RIGHT;
        return 0;
    }
    if (c == '\r') return KEY_ENTER;
    if (c == 27) return KEY_ESCAPE;
    if (c == 8) return KEY_BACKSPACE;
    return c;
#else
    unsigned char c = 0;
    if (read(STDIN_FILENO, &c, 1) != 1) return KEY_ESCAPE;
    if (c == 27) {
        unsigned char seq[2];
        if (read(STDIN_FILENO, &seq[0], 1) != 1) return KEY_ESCAPE;
        if (seq[0] == '[' && read(STDIN_FILENO, &seq[1], 1) == 1) {
            if (seq[1] == 'A') return KEY_UP;
            if (seq[1] == 'B') return KEY_DOWN;
            if (seq[1] == 'C') return KEY_RIGHT;
            if (seq[1] == 'D') return KEY_LEFT;
        }
        return KEY_ESCAPE;
    }
    if (c == '\n' || c == '\r') return KEY_ENTER;
    if (c == 127 || c == 8) return KEY_BACKSPACE;
    return (int)c;
#endif
}

} // namespace ui

// ============================================================
// BUS TYPES  -  each route is worked by a particular kind of bus
//
// There are three kinds of bus in this network.  Every route is
// assigned one type; any bus that arrives on that route inherits it,
// which is why buses queueing at a terminal can be told apart by
// colour and label.  "seats" and "note" give the fleet some flavour.
// ============================================================

struct BusType {
    string name;      // e.g. "Reggae Bus"
    int seats;        // passenger capacity
    int color;        // colour used for this type's queue chips
    string note;      // one-line description

    BusType() : seats(0), color(0) {}
    BusType(const string& n, int s, int c, const string& d)
        : name(n), seats(s), color(c), note(d) {}
};

// ============================================================
// 1. GRAPH  - each route is an ordered list of stops
//
// A "graph" normally means nodes joined by edges.  Here each route
// is a chain of stops, and the times between them are the edge
// weights.  Storing the stops in a vector preserves the order the
// bus actually drives them.
// ============================================================

// One bus route: an id ("R1"), its stops in order, the travel time
// (in minutes) between each pair of neighbouring stops, and which
// kind of bus works the route.
// weights is always one shorter than stops: N stops have N-1 gaps.
struct Route {
    string id;
    vector<string> stops;
    vector<int> weights;      // minutes between consecutive stops
    int typeIndex;            // which BusType works this route

    Route() : typeIndex(0) {}
    Route(const string& routeId, const vector<string>& stopList,
          const vector<int>& weightList, int busTypeIndex)
        : id(routeId), stops(stopList), weights(weightList),
          typeIndex(busTypeIndex) {}
};

// The Graph owns every route and answers questions about them:
// which route has a given id, how long it takes, where a stop sits
// on a route, and which routes call at a given stop.
class Graph {
private:
    vector<Route> routes;

public:
    // Add a whole route in one call, including its bus type.
    void addRoute(const string& id, const vector<string>& stopList,
                  const vector<int>& weightList, int busTypeIndex) {
        routes.push_back(Route(id, stopList, weightList, busTypeIndex));
    }

    int routeCount() const {
        return (int)routes.size();
    }

    const Route& routeAt(int index) const {
        return routes[index];
    }

    // Linear search for a route id; returns -1 if it is not there.
    int indexOf(const string& routeId) const {
        for (int i = 0; i < (int)routes.size(); i++) {
            if (routes[i].id == routeId) return i;
        }
        return -1;
    }

    // Sum every gap on a route to get the end-to-end travel time.
    int totalTime(int index) const {
        int total = 0;
        for (int i = 0; i < (int)routes[index].weights.size(); i++) {
            total += routes[index].weights[i];
        }
        return total;
    }

    // Short human-readable description such as "A <-> B".
    string label(int index) const {
        const Route& r = routes[index];
        if (r.stops.empty()) return r.id;
        return r.stops.front() + "  <->  " + r.stops.back();
    }

    // Find where "stopName" sits on a route.  Returns true and fills
    // "index" with the position (0-based), or false if not found.
    // The search is case-insensitive.
    bool findStop(const string& routeId, const string& stopName, int& index) const {
        int r = indexOf(routeId);
        if (r < 0) return false;
        string key = lowerCase(stopName);
        for (int i = 0; i < (int)routes[r].stops.size(); i++) {
            if (lowerCase(routes[r].stops[i]) == key) {
                index = i;
                return true;
            }
        }
        return false;
    }

    // Every route that stops at the given stop (e.g. {"R1", "R3"}).
    // Used by the terminal screens to know which routes are allowed.
    vector<string> routesServing(const string& stopName) const {
        vector<string> result;
        string key = lowerCase(stopName);
        for (int r = 0; r < (int)routes.size(); r++) {
            for (int i = 0; i < (int)routes[r].stops.size(); i++) {
                if (lowerCase(routes[r].stops[i]) == key) {
                    result.push_back(routes[r].id);
                    break;
                }
            }
        }
        return result;
    }
};

// ============================================================
// 2. HASH TABLE  - stops stored and found by name
//
// The table has a fixed 10 buckets.  A stop's bucket is chosen by
// adding up the ASCII values of the letters in its (lowercased)
// name and taking the remainder modulo 10.  Collisions are handled
// with separate chaining: each bucket is a vector of stops.
// ============================================================

// One stored stop.  "routes" caches the space-separated route ids
// that call here, e.g. "R1 R3", so the search card can show it fast.
struct Stop {
    string name;
    string routes;            // e.g. "R1 R3"

    Stop() {}
    Stop(const string& n) : name(n), routes("") {}
};

class HashTable {
private:
    vector< vector<Stop> > table;   // table[bucket] = chain of stops

    // The hash function itself: sum of letter codes, mod bucket count.
    int hash(const string& key) const {
        int total = 0;
        string lower = lowerCase(key);
        for (int i = 0; i < (int)lower.size(); i++) {
            total += (unsigned char)lower[i];
        }
        return total % (int)table.size();
    }

public:
    HashTable() {
        table.resize(10);     // 10 buckets
    }

    // Insert a stop name.  Returns false if it is already present,
    // so the same stop can never be added twice.
    bool add(const string& name) {
        if (find(name) != NULL) return false;
        table[hash(name)].push_back(Stop(name));
        return true;
    }

    // Look a stop up by name.  Returns a pointer to the stored Stop,
    // or NULL if missing.  If "probes" is given, it receives the
    // number of entries compared in the bucket (useful for the UI).
    Stop* find(const string& name, int* probes = NULL) {
        int bucket = hash(name);
        string key = lowerCase(name);
        int compared = 0;
        for (int i = 0; i < (int)table[bucket].size(); i++) {
            compared++;
            if (lowerCase(table[bucket][i].name) == key) {
                if (probes != NULL) *probes = compared;
                return &table[bucket][i];
            }
        }
        if (probes != NULL) *probes = compared;
        return NULL;
    }

    // The raw letter sum (before the modulo) - shown on the stop card
    // so the user can see how the bucket number is worked out.
    int hashSum(const string& name) const {
        int total = 0;
        string lower = lowerCase(name);
        for (int i = 0; i < (int)lower.size(); i++) {
            total += (unsigned char)lower[i];
        }
        return total;
    }

    // Which bucket a name maps to (the same maths as hash()).
    int bucketOf(const string& name) const {
        return hashSum(name) % (int)table.size();
    }

    int bucketCount() const {
        return (int)table.size();
    }

    // How many stops are chained in one bucket.
    int bucketSize(int bucket) const {
        if (bucket < 0 || bucket >= (int)table.size()) return 0;
        return (int)table[bucket].size();
    }

    const vector<Stop>& bucket(int index) const {
        return table[index];
    }

    // Total number of stops stored across all buckets.
    int size() const {
        int total = 0;
        for (int i = 0; i < (int)table.size(); i++) {
            total += (int)table[i].size();
        }
        return total;
    }

    // Every stop name, sorted alphabetically.  The live-search screen
    // filters this list, so lookups stay in a predictable order.
    vector<string> names() const {
        vector<string> result;
        for (int i = 0; i < (int)table.size(); i++) {
            for (int j = 0; j < (int)table[i].size(); j++) {
                result.push_back(table[i][j].name);
            }
        }
        sort(result.begin(), result.end());
        return result;
    }
};

// ============================================================
// 3. QUEUE  - FIFO order of buses at a terminal
//
// First In, First Out: buses join at the BACK (enqueue) and the bus
// that has waited longest leaves from the FRONT (dequeue).  A vector
// is used as the backing store; front() is index 0.
// ============================================================

// A single bus waiting at a terminal.  It carries the type of the
// route it was sent out on, so the UI can label and colour it.
struct Bus {
    string id;
    string route;
    int typeIndex;            // which BusType this bus is

    Bus() : typeIndex(0) {}
    Bus(const string& busId, const string& busRoute, int busTypeIndex)
        : id(busId), route(busRoute), typeIndex(busTypeIndex) {}
};

class Queue {
private:
    vector<Bus> buses;

public:
    // Join the BACK of the line.
    void enqueue(const Bus& bus) {
        buses.push_back(bus);              // join the BACK
    }

    // Remove and return the FRONT bus.  Returns false if empty,
    // so callers never read from an empty queue.
    bool dequeue(Bus& out) {
        if (buses.empty()) return false;
        out = buses.front();               // leave from the FRONT
        buses.erase(buses.begin());
        return true;
    }

    // Look at the FRONT bus without removing it.
    bool peek(Bus& out) const {
        if (buses.empty()) return false;
        out = buses.front();
        return true;
    }

    int size() const {
        return (int)buses.size();
    }

    bool empty() const {
        return buses.empty();
    }

    // Read a bus by position (0 = front), used for drawing the chips.
    const Bus& at(int index) const {
        return buses[index];
    }
};

// ------------------------------------------------------------
// Global demo state
//
// These objects are shared by every screen.  They are the three
// data structures plus the small extras the UI needs to draw itself.
// ------------------------------------------------------------

static Graph graph;                          // all routes
static HashTable stops;                      // stop name lookup
static map<string, Queue> terminalQueues;    // one queue per terminal
static vector<string> terminals;             // terminal names, in order
static vector<string> gStopNames;            // sorted stop names for search
static vector<BusType> busTypes;             // the fleet (3 kinds of bus)
static int busNumber = 0;                    // last bus id handed out

// ------------------------------------------------------------
// Build the demo data (same stops and routes as the simple file)
// ------------------------------------------------------------

// True if "list" already contains the route id "id" as a word.
// Prevents a stop being tagged with the same route twice.
static bool hasRouteToken(const string& list, const string& id) {
    istringstream in(list);
    string token;
    while (in >> token) {
        if (token == id) return true;
    }
    return false;
}

// Register one route in the graph AND update each stop's route list.
// "names" holds the stops in order; "times" holds the N-1 gaps
// between them; "typeIndex" says which bus type works the route.
// This is where the hash table and graph are linked.
static void buildRoute(const string& id, const char* names[], const int times[],
                       int count, int typeIndex) {
    vector<string> stopList;
    vector<int> weightList;

    for (int i = 0; i < count; i++) {
        stopList.push_back(names[i]);
        if (i < count - 1) weightList.push_back(times[i]);

        Stop* stop = stops.find(names[i]);
        if (stop != NULL && !hasRouteToken(stop->routes, id)) {
            if (!stop->routes.empty()) stop->routes += " ";
            stop->routes += id;
        }
    }
    graph.addRoute(id, stopList, weightList, typeIndex);
}

// Fill every structure with the sample Grenada bus network.
// Order matters: stops must exist in the hash table before the
// routes are built, because buildRoute() updates each stop's
// route list as it goes.
static void buildDemo() {
    const char* stopNames[] = {
        "St. George's Terminal", "Melville Street", "Grand Anse", "Portici",
        "Arnos Vale", "Tempe", "Grenville Terminal", "Sauteurs Terminal",
        "Victoria Terminal", "Lowlands"
    };
    for (int i = 0; i < 10; i++) stops.add(stopNames[i]);

    // Each route lists its stops in driving order.
    const char* r1[] = {"St. George's Terminal", "Melville Street", "Portici",
                        "Arnos Vale", "Tempe", "Grenville Terminal"};
    const char* r2[] = {"St. George's Terminal", "Melville Street", "Grand Anse",
                        "Lowlands", "Sauteurs Terminal"};
    const char* r3[] = {"St. George's Terminal", "Portici", "Victoria Terminal",
                        "Tempe", "Grenville Terminal"};

    // Travel time in minutes between each pair of neighbouring stops.
    // Note: N stops need N-1 times.  (The original simple file forgot
    // to pass these arrays, which is why it would not compile.)
    const int t1[] = {5, 12, 8, 10, 25};
    const int t2[] = {5, 15, 6, 50};
    const int t3[] = {14, 40, 30, 25};

    // The fleet.  Each route below picks one of these by index:
    //   0 = Reggae Bus, 1 = Coaster, 2 = City Bus
    busTypes.push_back(BusType("Reggae Bus", 20, ui::C_MAGENTA,
        "Colourful island minibus - loud, fast and frequent"));
    busTypes.push_back(BusType("Coaster", 30, ui::C_CYAN,
        "Air-conditioned coach for the longer coastal runs"));
    busTypes.push_back(BusType("City Bus", 45, ui::C_WHITE,
        "Large, steady bus for the busy town-to-town route"));

    buildRoute("R1", r1, t1, 6, 0);   // R1 worked by the Reggae Bus
    buildRoute("R2", r2, t2, 5, 1);   // R2 worked by the Coaster
    buildRoute("R3", r3, t3, 5, 2);   // R3 worked by the City Bus

    // The four places that keep a bus queue.
    terminals.push_back("St. George's Terminal");
    terminals.push_back("Grenville Terminal");
    terminals.push_back("Sauteurs Terminal");
    terminals.push_back("Victoria Terminal");

    // Start every queue empty.
    for (int i = 0; i < (int)terminals.size(); i++) {
        terminalQueues[terminals[i]] = Queue();
    }

    // Cache the sorted stop list once, for the live search screen.
    gStopNames = stops.names();
}

// Which fleet entry works a given route id.  Falls back to 0 so the
// UI never indexes past the end of busTypes.
static int busTypeIndexOfRoute(const string& routeId) {
    int routeIndex = graph.indexOf(routeId);
    if (routeIndex < 0) return 0;
    int t = graph.routeAt(routeIndex).typeIndex;
    if (t < 0 || t >= (int)busTypes.size()) return 0;
    return t;
}

// ------------------------------------------------------------
// Drawing helpers
//
// Every screen is built from these few pieces.  "inner" is the
// number of character columns between the left and right borders.
// They all pad with fitTo(), which is why borders always line up.
// ------------------------------------------------------------

// Left margin so the whole interface stays centred in the window.
static string M() {
    return spaces(ui::margin());
}

// Usable columns inside the border (content width minus 2 edges).
static int innerWidth() {
    return ui::contentWidth() - 2;
}

// Top edge of a box:  +----------------+
static void boxTop(int inner) {
    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.tl << repeatStr(ui::box.h, inner) << ui::box.tr << "\n";
    ui::setColor(ui::C_DEFAULT);
}

// Bottom edge of a box:  +----------------+
static void boxBottom(int inner) {
    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.bl << repeatStr(ui::box.h, inner) << ui::box.br << "\n";
    ui::setColor(ui::C_DEFAULT);
}

// A horizontal divider inside a box:  +----------------+
static void boxSeparator(int inner) {
    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.ml << repeatStr(ui::box.h, inner) << ui::box.mr << "\n";
    ui::setColor(ui::C_DEFAULT);
}

// One full row of text inside a box, padded to the exact width.
static void boxTextRow(const string& text, int inner, int color) {
    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    ui::setColor(color);
    cout << fitTo(text, inner);
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";
    ui::setColor(ui::C_DEFAULT);
}

// A blank row inside a box.
static void boxEmptyRow(int inner) {
    boxTextRow("", inner, ui::C_DEFAULT);
}

// A row with left-aligned text and right-aligned text, e.g. a menu
// item with a description.  When "selected" is true the whole row is
// drawn with the highlight colour (white on blue).
static void drawLRRow(const string& left, const string& right, int inner,
                      bool selected, int leftColor, int rightColor) {
    int rightW = (int)right.size();
    if (rightW > inner - 8) rightW = inner - 8;
    if (rightW < 0) rightW = 0;
    int leftW = inner - rightW - 2;
    if (leftW < 0) leftW = 0;

    string leftZone = fitTo(left, leftW);
    string rightZone = fitTo(right, rightW);

    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    if (selected) {
        ui::setColor(ui::C_SELECT);
        cout << leftZone << rightZone << "  ";
        ui::setColor(ui::C_DEFAULT);
    } else {
        ui::setColor(leftColor);
        cout << leftZone;
        ui::setColor(rightColor);
        cout << rightZone;
        ui::setColor(ui::C_DEFAULT);
        cout << "  ";
    }
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";
    ui::setColor(ui::C_DEFAULT);
}

// A "Key: value" row used on the stop card.  The key is fixed-width
// so all the values line up in a column.
static void drawKVRow(const string& key, const string& value, int inner,
                      int valueColor) {
    string left = string("  ") + key + ":";
    int leftW = (inner >= 60) ? 14 : 12;
    string leftZone = fitTo(left, leftW);
    string rightZone = fitTo(value, inner - leftW);

    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    ui::setColor(ui::C_YELLOW);
    cout << leftZone;
    ui::setColor(valueColor);
    cout << rightZone;
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";
    ui::setColor(ui::C_DEFAULT);
}

// The banner at the top of every screen: a box with the platform
// name and a subtitle describing the current screen.
static void drawHeader(const string& section) {
    int inner = innerWidth();
    string subtitle = section.empty()
        ? "Graph   |   Hash Table   |   Queue      Interactive Edition"
        : section;

    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.tl << repeatStr(ui::box.h, inner) << ui::box.tr << "\n";

    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    ui::setColor(ui::C_WHITE);
    cout << centerIn("G R E N A D A   B U S   P L A T F O R M", inner);
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";

    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    ui::setColor(ui::C_CYAN);
    cout << centerIn(subtitle, inner);
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";

    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.bl << repeatStr(ui::box.h, inner) << ui::box.br << "\n";
    ui::setColor(ui::C_DEFAULT);
    cout << "\n";
}

// A dim line at the bottom listing the keys that work on this screen.
static void drawFooter(const string& hint) {
    ui::setColor(ui::C_MUTED);
    cout << M() << "  " << truncateTo(hint, innerWidth() - 2) << "\n";
    ui::setColor(ui::C_DEFAULT);
}

// ------------------------------------------------------------
// Status line (last action + reminder)
//
// One shared message is remembered between redraws, so after you
// press a key the result ("G-3 arrived ...") stays visible under
// the screen until the next action replaces it.
// ------------------------------------------------------------

static string gStatus;
static int gStatusColor = ui::C_MUTED;

static void setStatus(const string& message, int color) {
    gStatus = message;
    gStatusColor = color;
}

// Draw the current status message, or a tip if there isn't one yet.
static void drawStatusLine(int inner, const string& tip) {
    cout << M() << "  ";
    if (gStatus.empty()) {
        ui::setColor(ui::C_MUTED);
        cout << truncateTo(tip, inner - 2);
    } else {
        ui::setColor(gStatusColor);
        cout << truncateTo(gStatus, inner - 2);
    }
    ui::setColor(ui::C_DEFAULT);
    cout << "\n";
}

// ------------------------------------------------------------
// Shared small drawing pieces
// ------------------------------------------------------------

// True if the stop name is one of the four terminals.  Used to draw
// the bigger green marker on the route map.
static bool isTerminalName(const string& name) {
    for (int i = 0; i < (int)terminals.size(); i++) {
        if (terminals[i] == name) return true;
    }
    return false;
}

// A simple text progress bar for a queue: [####......] 4
static string queueBar(int count, int width) {
    int filled = count;
    if (filled > width) filled = width;
    if (filled < 0) filled = 0;
    return "[" + repeatStr("#", filled) + repeatStr(".", width - filled)
         + "] " + intToStr(count);
}

// Prints "LABEL value" with the value in a highlight colour.
static void printStat(const string& label, int value, int valueColor) {
    ui::setColor(ui::C_MUTED);
    cout << label << " ";
    ui::setColor(valueColor);
    cout << value;
    ui::setColor(ui::C_DEFAULT);
}

// One stop on the route map: a marker, the stop name, and the
// running total travel time from the start of the route.
static void drawStopRow(const string& name, int cumulative,
                        bool terminal, int inner) {
    string marker = terminal ? "(O)" : "(o)";
    string right = intToStr(cumulative) + " min";
    int rightW = (int)right.size();
    int leftW = inner - rightW - 2;
    if (leftW < 14) leftW = 14;

    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    cout << "   ";
    ui::setColor(terminal ? ui::C_GREEN : ui::C_MUTED);
    cout << marker;
    ui::setColor(ui::C_WHITE);
    cout << fitTo(string(" ") + name, leftW - 6);
    ui::setColor(ui::C_YELLOW);
    cout << right;
    cout << "  ";
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";
    ui::setColor(ui::C_DEFAULT);
}

// ------------------------------------------------------------
// Screen: main menu (dashboard)
//
// The home screen: shows live counts and a list of the four feature
// screens.  Each screen is a separate function that runs its own
// key loop and returns when the user presses ESC.
// ------------------------------------------------------------

// Forward declarations so the menu can call screens defined later.
static void routesScreen();
static void findRouteScreen();
static void findStopScreen();
static void terminalsScreen();
static void statsScreen();

// Draw the dashboard.  "selected" is the highlighted menu line.
static void drawMainMenu(int selected) {
    ui::clear();
    drawHeader("");
    int inner = innerWidth();

    int waiting = 0;
    for (int i = 0; i < (int)terminals.size(); i++) {
        waiting += terminalQueues[terminals[i]].size();
    }

    cout << M() << "  ";
    printStat("ROUTES", graph.routeCount(), ui::C_YELLOW);
    cout << "      ";
    printStat("STOPS", stops.size(), ui::C_YELLOW);
    cout << "      ";
    printStat("TERMINALS", (int)terminals.size(), ui::C_YELLOW);
    cout << "      ";
    printStat("BUSES WAITING", waiting, waiting > 0 ? ui::C_GREEN : ui::C_MUTED);
    cout << "\n\n";

    static const char* labels[] = {
        "1.  Route Map",
        "2.  Find a Route",
        "3.  Find a Stop",
        "4.  Terminal Queues",
        "5.  Statistics",
        "0.  Exit"
    };
    static const char* descs[] = {
        "explore the routes stored in the graph",
        "search routes by id, stop or bus type",
        "live search in the stop hash table",
        "watch buses arrive and depart (FIFO)",
        "queue sizes and hash bucket load",
        "close the platform"
    };

    boxTop(inner);
    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    ui::setColor(ui::C_YELLOW);
    cout << fitTo("  MAIN MENU", inner);
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";
    boxSeparator(inner);
    boxEmptyRow(inner);

    for (int i = 0; i < 6; i++) {
        bool sel = (i == selected);
        string left = string(sel ? "  > " : "    ") + labels[i];
        int labelW = (inner >= 70) ? 30 : 26;
        string leftZone = fitTo(left, labelW);
        string rightZone = fitTo(descs[i], inner - labelW);

        ui::setColor(ui::C_BORDER);
        cout << M() << ui::box.v;
        if (sel) {
            ui::setColor(ui::C_SELECT);
            cout << leftZone << rightZone;
            ui::setColor(ui::C_DEFAULT);
        } else {
            ui::setColor(ui::C_WHITE);
            cout << leftZone;
            ui::setColor(ui::C_MUTED);
            cout << rightZone;
            ui::setColor(ui::C_DEFAULT);
        }
        ui::setColor(ui::C_BORDER);
        cout << ui::box.v << "\n";
    }

    boxEmptyRow(inner);
    boxBottom(inner);
    cout << "\n";
    drawFooter("UP / DOWN move     ENTER select     ESC quit");
    drawStatusLine(inner, "TIP: you can also press 1 - 5, or 0 to exit.");
}

// Run the screen for menu position "selected".
static void openMainMenuItem(int selected) {
    if (selected == 0) routesScreen();
    else if (selected == 1) findRouteScreen();
    else if (selected == 2) findStopScreen();
    else if (selected == 3) terminalsScreen();
    else if (selected == 4) statsScreen();
}

// The menu key loop: redraw, wait for a key, react, repeat.
// UP/DOWN wrap around the list; 1-5 jump straight to a screen.
static void mainMenu() {
    int selected = 0;

    while (true) {
        drawMainMenu(selected);
        int key = ui::readKey();

        if (key == ui::KEY_UP) {
            selected = (selected + 5) % 6;
        } else if (key == ui::KEY_DOWN) {
            selected = (selected + 1) % 6;
        } else if (key == ui::KEY_ESCAPE || key == 'q' || key == 'Q' || key == '0') {
            return;
        } else if (key >= '1' && key <= '5') {
            selected = key - '1';
            openMainMenuItem(selected);
        } else if (key == ui::KEY_ENTER) {
            if (selected == 5) return;
            openMainMenuItem(selected);
        }
    }
}

// ------------------------------------------------------------
// Screen: route map (graph)
//
// Top half lists the routes; bottom half draws the selected route
// as a station-style diagram: each stop, the minutes to the next
// stop, and a running total from the start.
// ------------------------------------------------------------

static void drawRoutes(int selected) {
    ui::clear();
    drawHeader("ROUTE MAP   --   Graph: ordered stops with travel times");
    int inner = innerWidth();

    cout << M() << "  ";
    ui::setColor(ui::C_MUTED);
    cout << "Use UP / DOWN to inspect a route.  ESC returns to the menu.\n\n";
    ui::setColor(ui::C_DEFAULT);

    boxTop(inner);
    for (int i = 0; i < graph.routeCount(); i++) {
        const Route& r = graph.routeAt(i);
        bool sel = (i == selected);
        string left = string(sel ? "  > " : "    ") + r.id + "   " + graph.label(i);
        string right = intToStr((int)r.stops.size()) + " stops   "
                     + intToStr(graph.totalTime(i)) + " min";
        drawLRRow(left, right, inner, sel, ui::C_WHITE, ui::C_MUTED);
    }
    boxBottom(inner);
    cout << "\n";

    const Route& route = graph.routeAt(selected);
    const BusType& bt = busTypes[route.typeIndex];
    boxTop(inner);
    drawLRRow(string("  ") + route.id + "   ROUTE DETAIL",
              intToStr((int)route.stops.size()) + " stops   total "
              + intToStr(graph.totalTime(selected)) + " min",
              inner, false, ui::C_YELLOW, ui::C_MUTED);
    boxTextRow("    Bus type: " + bt.name + "   (" + intToStr(bt.seats)
               + " seats)", inner, ui::C_CYAN);
    boxSeparator(inner);

    int cumulative = 0;
    for (int i = 0; i < (int)route.stops.size(); i++) {
        if (i > 0) {
            boxTextRow("    |  " + intToStr(route.weights[i - 1]) + " min",
                       inner, ui::C_MUTED);
            cumulative += route.weights[i - 1];
        }
        drawStopRow(route.stops[i], cumulative,
                    isTerminalName(route.stops[i]), inner);
    }
    boxSeparator(inner);
    boxTextRow("    Total travel time: " + intToStr(cumulative) + " min",
               inner, ui::C_YELLOW);
    boxBottom(inner);
    cout << "\n";
    drawFooter("UP / DOWN choose a route     1 - 3 jump     ESC back");
}

static void routesScreen() {
    int selected = 0;
    while (true) {
        drawRoutes(selected);
        int key = ui::readKey();
        if (key == ui::KEY_ESCAPE) return;
        if (key == ui::KEY_UP || key == ui::KEY_LEFT) {
            selected = (selected + graph.routeCount() - 1) % graph.routeCount();
        } else if (key == ui::KEY_DOWN || key == ui::KEY_RIGHT) {
            selected = (selected + 1) % graph.routeCount();
        } else if (key >= '1' && key < '1' + graph.routeCount()) {
            selected = key - '1';
        }
    }
}

// ------------------------------------------------------------
// Screen: find a stop (hash table, live search)
//
// As the user types, the cached stop list is filtered.  The selected
// stop is then looked up for real in the hash table so the card can
// show its bucket, letter sum, and number of comparisons.
// ------------------------------------------------------------

static const int MAX_MATCH_ROWS = 6;   // rows that fit on screen

// Fill "matches" with every stop whose name contains "query"
// (case-insensitive).  An empty query matches all stops.
static void filterStops(const string& query, vector<string>& matches) {
    matches.clear();
    string q = lowerCase(query);
    for (int i = 0; i < (int)gStopNames.size(); i++) {
        if (q.empty() || lowerCase(gStopNames[i]).find(q) != string::npos) {
            matches.push_back(gStopNames[i]);
        }
    }
}

// Build the "R1 stop 3/6    R3 stop 1/5" text for the stop card,
// showing where the stop sits on each route that serves it.
static string servedByText(const string& name) {
    vector<string> ids = graph.routesServing(name);
    string text;
    for (int i = 0; i < (int)ids.size(); i++) {
        int position = 0;
        graph.findStop(ids[i], name, position);
        int routeIndex = graph.indexOf(ids[i]);
        int count = (routeIndex >= 0)
                  ? (int)graph.routeAt(routeIndex).stops.size() : 0;
        if (!text.empty()) text += "    ";
        text += ids[i] + " stop " + intToStr(position + 1) + "/" + intToStr(count);
    }
    if (text.empty()) text = "not served by any route";
    return text;
}

// Draw the search box, the scrolling list of matches (sliding window
// of MAX_MATCH_ROWS), and the detail card for the highlighted stop.
static void drawFindScreen(const string& query, const vector<string>& matches,
                           int selected) {
    ui::clear();
    drawHeader("STOP LOOKUP   --   Hash table: stop name to routes");
    int inner = innerWidth();

    cout << M() << "  ";
    ui::setColor(ui::C_YELLOW);
    cout << "SEARCH STOPS";
    ui::setColor(ui::C_MUTED);
    cout << "   type a name or part of a name\n";
    ui::setColor(ui::C_DEFAULT);

    boxTop(inner);
    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    ui::setColor(ui::C_YELLOW);
    cout << "  > ";
    ui::setColor(ui::C_WHITE);
    cout << query;
    ui::setColor(ui::C_MUTED);
    cout << "_";
    int used = 4 + (int)query.size() + 1;
    if (used < inner) cout << spaces(inner - used);
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";
    boxBottom(inner);
    cout << "\n";

    int total = (int)matches.size();
    int start = 0;
    if (total > MAX_MATCH_ROWS) {
        start = selected - MAX_MATCH_ROWS + 1;
        if (start < 0) start = 0;
        if (start > total - MAX_MATCH_ROWS) start = total - MAX_MATCH_ROWS;
    }
    int end = start + MAX_MATCH_ROWS;
    if (end > total) end = total;

    boxTop(inner);
    string range = total > 0
        ? (intToStr(start + 1) + "-" + intToStr(end) + " of " + intToStr(total))
        : string("no matches");
    drawLRRow("  MATCHES (" + intToStr(total) + ")", range, inner,
              false, ui::C_YELLOW, ui::C_MUTED);

    for (int row = 0; row < MAX_MATCH_ROWS; row++) {
        int index = start + row;
        if (index < total) {
            bool sel = (index == selected);
            string left = string(sel ? "  > " : "    ") + matches[index];
            string right = "bucket " + intToStr(stops.bucketOf(matches[index]))
                         + "/" + intToStr(stops.bucketCount());
            drawLRRow(left, right, inner, sel, ui::C_WHITE, ui::C_MUTED);
        } else {
            boxEmptyRow(inner);
        }
    }
    boxBottom(inner);
    cout << "\n";

    if (total > 0) {
        const string& name = matches[selected];
        int probes = 0;
        Stop* found = stops.find(name, &probes);
        int bucket = stops.bucketOf(name);
        int entries = stops.bucketSize(bucket);

        string routeText = (found != NULL) ? found->routes : string("none");
        if (routeText.empty()) routeText = "none";

        string hashText = "bucket " + intToStr(bucket) + "/"
                        + intToStr(stops.bucketCount())
                        + "  |  sum " + intToStr(stops.hashSum(name))
                        + "  |  " + intToStr(entries)
                        + (entries == 1 ? " entry, " : " entries, ")
                        + intToStr(probes) + " comparison"
                        + (probes == 1 ? "" : "s");

        boxTop(inner);
        drawKVRow("STOP CARD", name, inner, ui::C_WHITE);
        drawKVRow("Routes", routeText, inner, ui::C_GREEN);
        drawKVRow("Hash", hashText, inner, ui::C_MUTED);
        drawKVRow("Serves", servedByText(name), inner, ui::C_CYAN);
        boxBottom(inner);
    } else {
        boxTop(inner);
        boxTextRow("  No stop matches that search.", inner, ui::C_RED);
        boxTextRow("  Try 'grand', 'portici' or 'terminal'.", inner, ui::C_MUTED);
        boxBottom(inner);
    }

    cout << "\n";
    drawFooter("TYPE to filter     UP / DOWN pick     BACKSPACE delete     ESC back");
}

// The search key loop.  Printable characters are appended to the
// query, BACKSPACE deletes one, UP/DOWN move the selection.
static void findStopScreen() {
    string query;
    vector<string> matches;
    int selected = 0;

    while (true) {
        filterStops(query, matches);
        int count = (int)matches.size();
        if (selected >= count) selected = count - 1;
        if (selected < 0) selected = 0;

        drawFindScreen(query, matches, selected);
        int key = ui::readKey();

        if (key == ui::KEY_ESCAPE) return;

        if (key == ui::KEY_UP && count > 0) {
            selected = (selected + count - 1) % count;
        } else if (key == ui::KEY_DOWN && count > 0) {
            selected = (selected + 1) % count;
        } else if (key == ui::KEY_BACKSPACE) {
            if (!query.empty()) {
                query.erase(query.size() - 1);
                selected = 0;
            }
        } else if (key >= 32 && key < 127) {
            if ((int)query.size() < 28) {
                query += (char)key;
                selected = 0;
            }
        }
    }
}

// ------------------------------------------------------------
// Screen: find a route (graph search)
//
// A live search over the graph.  A route matches if the query is
// contained in its id, one of its stop names, or its bus type name,
// so "R1", "portici" and "coaster" all find something useful.
// ------------------------------------------------------------

// Fill "matches" with the indices of every route that matches query.
static void filterRoutes(const string& query, vector<int>& matches) {
    matches.clear();
    string q = lowerCase(query);

    for (int i = 0; i < graph.routeCount(); i++) {
        const Route& r = graph.routeAt(i);
        bool ok = q.empty();

        if (!ok && lowerCase(r.id).find(q) != string::npos) ok = true;
        if (!ok && r.typeIndex >= 0 && r.typeIndex < (int)busTypes.size()
            && lowerCase(busTypes[r.typeIndex].name).find(q) != string::npos) {
            ok = true;
        }
        for (int s = 0; !ok && s < (int)r.stops.size(); s++) {
            if (lowerCase(r.stops[s]).find(q) != string::npos) ok = true;
        }
        if (ok) matches.push_back(i);
    }
}

// The stops of a route joined with arrows: "A -> B -> C".
static string routePathText(const Route& route) {
    string text;
    for (int i = 0; i < (int)route.stops.size(); i++) {
        if (!text.empty()) text += " -> ";
        text += route.stops[i];
    }
    return text;
}

static void drawFindRouteScreen(const string& query,
                                const vector<int>& matches, int selected) {
    ui::clear();
    drawHeader("ROUTE LOOKUP   --   search the graph by id, stop or bus type");
    int inner = innerWidth();

    cout << M() << "  ";
    ui::setColor(ui::C_YELLOW);
    cout << "SEARCH ROUTES";
    ui::setColor(ui::C_MUTED);
    cout << "   type a route id, stop name or bus type\n";
    ui::setColor(ui::C_DEFAULT);

    // Search box.
    boxTop(inner);
    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    ui::setColor(ui::C_YELLOW);
    cout << "  > ";
    ui::setColor(ui::C_WHITE);
    cout << query;
    ui::setColor(ui::C_MUTED);
    cout << "_";
    int used = 4 + (int)query.size() + 1;
    if (used < inner) cout << spaces(inner - used);
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";
    boxBottom(inner);
    cout << "\n";

    // Scrolling match list.
    int total = (int)matches.size();
    int start = 0;
    if (total > MAX_MATCH_ROWS) {
        start = selected - MAX_MATCH_ROWS + 1;
        if (start < 0) start = 0;
        if (start > total - MAX_MATCH_ROWS) start = total - MAX_MATCH_ROWS;
    }
    int end = start + MAX_MATCH_ROWS;
    if (end > total) end = total;

    boxTop(inner);
    string range = total > 0
        ? (intToStr(start + 1) + "-" + intToStr(end) + " of " + intToStr(total))
        : string("no matches");
    drawLRRow("  MATCHES (" + intToStr(total) + ")", range, inner,
              false, ui::C_YELLOW, ui::C_MUTED);

    for (int row = 0; row < MAX_MATCH_ROWS; row++) {
        int index = start + row;
        if (index < total) {
            int r = matches[index];
            const Route& route = graph.routeAt(r);
            bool sel = (index == selected);
            string left = string(sel ? "  > " : "    ") + route.id
                        + "   " + graph.label(r);
            string right = intToStr((int)route.stops.size()) + " stops   "
                         + intToStr(graph.totalTime(r)) + " min";
            drawLRRow(left, right, inner, sel, ui::C_WHITE, ui::C_MUTED);
        } else {
            boxEmptyRow(inner);
        }
    }
    boxBottom(inner);
    cout << "\n";

    // Detail card for the highlighted route.
    if (total > 0) {
        int r = matches[selected];
        const Route& route = graph.routeAt(r);
        const BusType& bt = busTypes[route.typeIndex];

        boxTop(inner);
        drawKVRow("Route", route.id + "   " + graph.label(r), inner, ui::C_WHITE);
        drawKVRow("Bus type", bt.name + "   (" + intToStr(bt.seats) + " seats)",
                  inner, ui::C_CYAN);
        drawKVRow("About", bt.note, inner, ui::C_MUTED);
        drawKVRow("Stops", routePathText(route), inner, ui::C_GREEN);
        drawKVRow("Timing", intToStr((int)route.stops.size()) + " stops, "
                  + intToStr(graph.totalTime(r)) + " min end to end",
                  inner, ui::C_YELLOW);
        boxBottom(inner);
    } else {
        boxTop(inner);
        boxTextRow("  No route matches that search.", inner, ui::C_RED);
        boxTextRow("  Try 'R1', 'portici' or 'coaster'.", inner, ui::C_MUTED);
        boxBottom(inner);
    }

    cout << "\n";
    drawFooter("TYPE to filter     UP / DOWN pick     BACKSPACE delete     ESC back");
}

static void findRouteScreen() {
    string query;
    vector<int> matches;
    int selected = 0;

    while (true) {
        filterRoutes(query, matches);
        int count = (int)matches.size();
        if (selected >= count) selected = count - 1;
        if (selected < 0) selected = 0;

        drawFindRouteScreen(query, matches, selected);
        int key = ui::readKey();

        if (key == ui::KEY_ESCAPE) return;

        if (key == ui::KEY_UP && count > 0) {
            selected = (selected + count - 1) % count;
        } else if (key == ui::KEY_DOWN && count > 0) {
            selected = (selected + 1) % count;
        } else if (key == ui::KEY_BACKSPACE) {
            if (!query.empty()) {
                query.erase(query.size() - 1);
                selected = 0;
            }
        } else if (key >= 32 && key < 127) {
            if ((int)query.size() < 28) {
                query += (char)key;
                selected = 0;
            }
        }
    }
}

// ------------------------------------------------------------
// Screen: terminal picker
//
// Lists the four terminals with the routes they serve and a bar
// showing how many buses are waiting in each queue.  ENTER (or
// 1-4) opens that terminal's queue screen.
// ------------------------------------------------------------

static void terminalQueueScreen(const string& terminal);

// Join route ids into one space-separated string: {"R1","R3"} -> "R1 R3".
static string joinRoutes(const vector<string>& ids) {
    string text;
    for (int i = 0; i < (int)ids.size(); i++) {
        if (!text.empty()) text += " ";
        text += ids[i];
    }
    return text;
}

// Draw the terminal list.  Each row has three zones (name, routes,
// queue bar) padded to fixed widths so everything lines up.
static void drawTerminals(int selected) {
    ui::clear();
    drawHeader("TERMINALS   --   one FIFO queue per terminal");
    int inner = innerWidth();

    cout << M() << "  ";
    ui::setColor(ui::C_MUTED);
    cout << "Each terminal has its own first-in, first-out bus queue.\n\n";
    ui::setColor(ui::C_DEFAULT);

    boxTop(inner);
    for (int i = 0; i < (int)terminals.size(); i++) {
        bool sel = (i == selected);
        int count = terminalQueues[terminals[i]].size();
        string routesText = "routes " + joinRoutes(graph.routesServing(terminals[i]));
        string bar = queueBar(count, 10);
        string left = string(sel ? "  > " : "    ") + terminals[i];

        int rightW = (int)bar.size();
        int leftW = 30;
        if (leftW > inner - rightW - 14) leftW = inner - rightW - 14;
        if (leftW < 10) leftW = 10;
        int middleW = inner - leftW - rightW - 4;
        if (middleW < 0) middleW = 0;

        string leftZone = fitTo(left, leftW);
        string middleZone = fitTo(routesText, middleW);
        string rightZone = fitTo(bar, rightW);

        ui::setColor(ui::C_BORDER);
        cout << M() << ui::box.v;
        if (sel) {
            ui::setColor(ui::C_SELECT);
            cout << leftZone << middleZone << "  " << rightZone << "  ";
            ui::setColor(ui::C_DEFAULT);
        } else {
            ui::setColor(ui::C_WHITE);
            cout << leftZone;
            ui::setColor(ui::C_MUTED);
            cout << middleZone << "  ";
            ui::setColor(count > 0 ? ui::C_GREEN : ui::C_MUTED);
            cout << rightZone;
            ui::setColor(ui::C_DEFAULT);
            cout << "  ";
        }
        ui::setColor(ui::C_BORDER);
        cout << ui::box.v << "\n";
        ui::setColor(ui::C_DEFAULT);
    }
    boxBottom(inner);
    cout << "\n";
    drawFooter("UP / DOWN choose     ENTER open queue     1 - 4 jump     ESC back");
    drawStatusLine(inner, "TIP: open a terminal, then press A to send in a bus.");
}

// Terminal picker key loop.
static void terminalsScreen() {
    int selected = 0;
    while (true) {
        drawTerminals(selected);
        int key = ui::readKey();

        if (key == ui::KEY_ESCAPE) return;
        if (key == ui::KEY_UP) {
            selected = (selected + (int)terminals.size() - 1)
                     % (int)terminals.size();
        } else if (key == ui::KEY_DOWN) {
            selected = (selected + 1) % (int)terminals.size();
        } else if (key == ui::KEY_ENTER) {
            terminalQueueScreen(terminals[selected]);
        } else if (key >= '1' && key < '1' + (int)terminals.size()) {
            selected = key - '1';
            terminalQueueScreen(terminals[selected]);
        }
    }
}

// ------------------------------------------------------------
// Screen: one terminal queue
//
// Draws each waiting bus as a little "chip".  The front bus is green.
// When a bus arrives or departs, that chip is briefly drawn in
// yellow or red to make the change easy to see.
// ------------------------------------------------------------

// Draw up to two rows of bus chips.  "highlight" is the position of
// the chip to flash (or -1 for none) using "highlightColor".
static void drawBusChips(const Queue& q, int highlight, int highlightColor,
                         int inner) {
    int chipW = 14;
    int gap = 3;
    int perRow = (inner - 3 + gap) / (chipW + gap);
    if (perRow < 1) perRow = 1;

    int maxChips = perRow * 2;
    int shown = q.size();
    if (shown > maxChips) shown = maxChips;

    if (shown == 0) {
        boxTextRow("   (empty)  no buses waiting - press A to send one in",
                   inner, ui::C_MUTED);
        return;
    }

    drawLRRow("   FRONT", "BACK   ", inner, false, ui::C_GREEN, ui::C_MUTED);

    for (int rowStart = 0; rowStart < shown; rowStart += perRow) {
        int count = shown - rowStart;
        if (count > perRow) count = perRow;
        int used = 3 + count * chipW + (count - 1) * gap;

        // top edges (green frame on the front bus, otherwise type colour)
        ui::setColor(ui::C_BORDER);
        cout << M() << ui::box.v << "   ";
        for (int c = 0; c < count; c++) {
            int index = rowStart + c;
            int edge = (index == highlight) ? highlightColor
                     : (index == 0 ? ui::C_GREEN
                                   : busTypes[q.at(index).typeIndex].color);
            ui::setColor(edge);
            cout << ui::box.tl << repeatStr(ui::box.h, chipW - 2) << ui::box.tr;
            ui::setColor(ui::C_DEFAULT);
            if (c + 1 < count) cout << spaces(gap);
        }
        if (used < inner) cout << spaces(inner - used);
        ui::setColor(ui::C_BORDER);
        cout << ui::box.v << "\n";

        // bus id and route, coloured by bus type
        ui::setColor(ui::C_BORDER);
        cout << M() << ui::box.v << "   ";
        for (int c = 0; c < count; c++) {
            int index = rowStart + c;
            const Bus& bus = q.at(index);
            int text = (index == highlight) ? highlightColor
                     : busTypes[bus.typeIndex].color;
            string inside = " " + fitTo(bus.id, 7) + fitTo(bus.route, 2) + "  ";
            ui::setColor(text);
            cout << ui::box.v << inside << ui::box.v;
            ui::setColor(ui::C_DEFAULT);
            if (c + 1 < count) cout << spaces(gap);
        }
        if (used < inner) cout << spaces(inner - used);
        ui::setColor(ui::C_BORDER);
        cout << ui::box.v << "\n";

        // bus type name, so different buses are easy to tell apart
        ui::setColor(ui::C_BORDER);
        cout << M() << ui::box.v << "   ";
        for (int c = 0; c < count; c++) {
            int index = rowStart + c;
            const Bus& bus = q.at(index);
            int text = (index == highlight) ? highlightColor
                     : busTypes[bus.typeIndex].color;
            string inside = " " + fitTo(busTypes[bus.typeIndex].name, 10) + " ";
            ui::setColor(text);
            cout << ui::box.v << inside << ui::box.v;
            ui::setColor(ui::C_DEFAULT);
            if (c + 1 < count) cout << spaces(gap);
        }
        if (used < inner) cout << spaces(inner - used);
        ui::setColor(ui::C_BORDER);
        cout << ui::box.v << "\n";

        // bottom edges
        ui::setColor(ui::C_BORDER);
        cout << M() << ui::box.v << "   ";
        for (int c = 0; c < count; c++) {
            int index = rowStart + c;
            int edge = (index == highlight) ? highlightColor
                     : (index == 0 ? ui::C_GREEN
                                   : busTypes[q.at(index).typeIndex].color);
            ui::setColor(edge);
            cout << ui::box.bl << repeatStr(ui::box.h, chipW - 2) << ui::box.br;
            ui::setColor(ui::C_DEFAULT);
            if (c + 1 < count) cout << spaces(gap);
        }
        if (used < inner) cout << spaces(inner - used);
        ui::setColor(ui::C_BORDER);
        cout << ui::box.v << "\n";
        ui::setColor(ui::C_DEFAULT);
    }

    if (q.size() > shown) {
        boxTextRow("   ... plus " + intToStr(q.size() - shown)
                   + " more buses behind", inner, ui::C_MUTED);
    }
}

// Draw the whole queue screen: summary line, bus chips, key help,
// footer and status line.
static void drawQueueScreen(const string& terminal, int highlight,
                            int highlightColor) {
    ui::clear();
    drawHeader("TERMINAL QUEUE   --   " + terminal);
    int inner = innerWidth();
    Queue& q = terminalQueues[terminal];

    vector<string> routes = graph.routesServing(terminal);
    string routeText = routes.empty() ? string("none") : joinRoutes(routes);
    Bus front;
    bool hasFront = q.peek(front);

    cout << M() << "  ";
    ui::setColor(ui::C_MUTED); cout << "ROUTES ";
    ui::setColor(ui::C_GREEN); cout << routeText;
    ui::setColor(ui::C_MUTED); cout << "      WAITING ";
    ui::setColor(ui::C_YELLOW); cout << q.size();
    ui::setColor(ui::C_MUTED); cout << "      NEXT ";
    if (hasFront) {
        ui::setColor(busTypes[front.typeIndex].color);
        cout << front.id << "  (" << front.route << ", "
             << busTypes[front.typeIndex].name << ")";
    } else {
        ui::setColor(ui::C_MUTED);
        cout << "none";
    }
    ui::setColor(ui::C_DEFAULT);
    cout << "\n\n";

    boxTop(inner);
    drawLRRow("  BUSES AT THIS TERMINAL", "FIFO order", inner,
              false, ui::C_YELLOW, ui::C_MUTED);
    boxEmptyRow(inner);
    drawBusChips(q, highlight, highlightColor, inner);
    boxBottom(inner);
    cout << "\n";

    boxTop(inner);
    boxTextRow("  [A] Bus arrives      [D] Depart front      [P] Peek next",
               inner, ui::C_WHITE);
    boxTextRow("  [S] Simulate 3       [ESC] Back to terminals",
               inner, ui::C_WHITE);
    boxBottom(inner);
    cout << "\n";

    drawFooter("Buses join at the BACK and leave from the FRONT.");
    drawStatusLine(inner, "Press A, D, P or S.");
}

// Small pop-up that asks which route an arriving bus will serve.
// Returns the chosen route id, or "" if the user cancels.  If the
// terminal is served by only one route, that route is returned
// immediately without showing the pop-up.
static string chooseRouteForTerminal(const string& terminal) {
    vector<string> routes = graph.routesServing(terminal);
    if (routes.empty()) return "";
    if (routes.size() == 1) return routes[0];

    int selected = 0;
    while (true) {
        ui::clear();
        drawHeader("BUS ARRIVAL   --   " + terminal);
        int inner = innerWidth();

        cout << M() << "  ";
        ui::setColor(ui::C_MUTED);
        cout << "Which route will this arriving bus serve?\n\n";
        ui::setColor(ui::C_DEFAULT);

        boxTop(inner);
        for (int i = 0; i < (int)routes.size(); i++) {
            bool sel = (i == selected);
            int routeIndex = graph.indexOf(routes[i]);
            const BusType& bt = busTypes[graph.routeAt(routeIndex).typeIndex];
            string left = string(sel ? "  > " : "    ") + routes[i]
                        + "   " + graph.label(routeIndex);
            string right = bt.name + "   "
                         + intToStr(graph.totalTime(routeIndex)) + " min";
            drawLRRow(left, right, inner, sel, ui::C_WHITE, ui::C_MUTED);
        }
        boxBottom(inner);
        cout << "\n";
        drawFooter("UP / DOWN choose     ENTER confirm     ESC cancel");

        int key = ui::readKey();
        if (key == ui::KEY_ESCAPE) return "";
        if (key == ui::KEY_UP) {
            selected = (selected + (int)routes.size() - 1) % (int)routes.size();
        } else if (key == ui::KEY_DOWN) {
            selected = (selected + 1) % (int)routes.size();
        } else if (key == ui::KEY_ENTER) {
            return routes[selected];
        } else if (key >= '1' && key < '1' + (int)routes.size()) {
            return routes[key - '1'];
        }
    }
}

// The queue key loop.  Each action changes the queue, then redraws
// (sometimes twice: once to flash, once to settle).
//   A = a bus arrives          D = front bus departs
//   P = peek at the front      S = simulate three arrivals
static void terminalQueueScreen(const string& terminal) {
    Queue& q = terminalQueues[terminal];
    setStatus("Managing the queue at " + terminal + ".", ui::C_MUTED);

    while (true) {
        drawQueueScreen(terminal, -1, ui::C_WHITE);
        int key = ui::readKey();

        if (key == ui::KEY_ESCAPE) return;

        if (key == 'a' || key == 'A') {
            vector<string> routes = graph.routesServing(terminal);
            if (routes.empty()) {
                setStatus("No route serves this terminal.", ui::C_RED);
                continue;
            }
            string route = chooseRouteForTerminal(terminal);
            if (route.empty()) continue;

            busNumber++;
            Bus bus("G-" + intToStr(busNumber), route,
                    busTypeIndexOfRoute(route));
            q.enqueue(bus);
            setStatus(busTypes[bus.typeIndex].name + " " + bus.id
                      + " arrived on route " + route
                      + " and joined the BACK.", ui::C_GREEN);
            drawQueueScreen(terminal, q.size() - 1, ui::C_YELLOW);
            ui::sleepMs(350);
        } else if (key == 'd' || key == 'D') {
            if (q.empty()) {
                setStatus("The queue is empty - no bus to depart.", ui::C_RED);
            } else {
                Bus front;
                q.peek(front);
                setStatus(busTypes[front.typeIndex].name + " " + front.id
                          + " departed from the FRONT (route "
                          + front.route + ").", ui::C_GREEN);
                drawQueueScreen(terminal, 0, ui::C_RED);
                ui::sleepMs(350);
                Bus removed;
                q.dequeue(removed);
            }
        } else if (key == 'p' || key == 'P') {
            Bus front;
            if (q.peek(front)) {
                setStatus("Next bus: " + busTypes[front.typeIndex].name + " "
                          + front.id + " (route " + front.route + ").",
                          ui::C_YELLOW);
            } else {
                setStatus("Queue is empty.", ui::C_RED);
            }
        } else if (key == 's' || key == 'S') {
            vector<string> routes = graph.routesServing(terminal);
            if (routes.empty()) {
                setStatus("No route serves this terminal.", ui::C_RED);
                continue;
            }
            for (int i = 0; i < 3; i++) {
                string route = routes[busNumber % (int)routes.size()];
                busNumber++;
                Bus bus("G-" + intToStr(busNumber), route,
                        busTypeIndexOfRoute(route));
                q.enqueue(bus);
                setStatus(busTypes[bus.typeIndex].name + " " + bus.id
                          + " arrived (simulation) and joined the BACK.",
                          ui::C_GREEN);
                drawQueueScreen(terminal, q.size() - 1, ui::C_YELLOW);
                ui::sleepMs(260);
            }
            setStatus("Simulation added 3 buses. " + intToStr(q.size())
                      + " waiting now.", ui::C_CYAN);
        }
    }
}

// ------------------------------------------------------------
// Screen: statistics
//
// A one-page snapshot: overall counts, every queue as a bar, and the
// hash table bucket by bucket so collisions are easy to see.
// ------------------------------------------------------------

// One hash bucket rendered as a bar plus the names chained in it.
static string bucketLine(int index) {
    int count = stops.bucketSize(index);
    int filled = count > 8 ? 8 : count;
    string bar = repeatStr("#", filled) + repeatStr(".", 8 - filled);

    string names;
    const vector<Stop>& entries = stops.bucket(index);
    for (int i = 0; i < (int)entries.size(); i++) {
        if (!names.empty()) names += ", ";
        names += entries[i].name;
    }
    if (names.empty()) names = "(empty)";

    return "  [ " + intToStr(index) + "] " + bar + " " + intToStr(count)
         + "  " + names;
}

// Draw the statistics page.
static void drawStats() {
    ui::clear();
    drawHeader("STATISTICS   --   structures at a glance");
    int inner = innerWidth();

    int waiting = 0;
    for (int i = 0; i < (int)terminals.size(); i++) {
        waiting += terminalQueues[terminals[i]].size();
    }

    boxTop(inner);
    string plain = "  ROUTES " + intToStr(graph.routeCount())
                 + "    STOPS " + intToStr(stops.size())
                 + "    BUCKETS " + intToStr(stops.bucketCount())
                 + "    TERMINALS " + intToStr((int)terminals.size())
                 + "    WAITING " + intToStr(waiting);

    ui::setColor(ui::C_BORDER);
    cout << M() << ui::box.v;
    cout << "  ";
    printStat("ROUTES", graph.routeCount(), ui::C_YELLOW);
    cout << "    ";
    printStat("STOPS", stops.size(), ui::C_YELLOW);
    cout << "    ";
    printStat("BUCKETS", stops.bucketCount(), ui::C_YELLOW);
    cout << "    ";
    printStat("TERMINALS", (int)terminals.size(), ui::C_YELLOW);
    cout << "    ";
    printStat("WAITING", waiting, waiting > 0 ? ui::C_GREEN : ui::C_MUTED);
    if ((int)plain.size() < inner) cout << spaces(inner - (int)plain.size());
    ui::setColor(ui::C_BORDER);
    cout << ui::box.v << "\n";
    boxBottom(inner);
    cout << "\n";

    ui::setColor(ui::C_YELLOW);
    cout << M() << "  QUEUE LENGTHS\n";
    ui::setColor(ui::C_DEFAULT);

    boxTop(inner);
    for (int i = 0; i < (int)terminals.size(); i++) {
        int count = terminalQueues[terminals[i]].size();
        drawLRRow("  " + terminals[i], queueBar(count, 12), inner,
                  false, ui::C_WHITE, ui::C_MUTED);
    }
    boxBottom(inner);
    cout << "\n";

    ui::setColor(ui::C_YELLOW);
    cout << M() << "  HASH TABLE   ("
         << stops.bucketCount() << " buckets, separate chaining)\n";
    ui::setColor(ui::C_DEFAULT);

    int colW = (inner - 3) / 2;
    int rightW = inner - colW - 3;
    boxTop(inner);
    for (int row = 0; row < stops.bucketCount() / 2; row++) {
        string left = bucketLine(row);
        string right = bucketLine(row + stops.bucketCount() / 2);
        ui::setColor(ui::C_BORDER);
        cout << M() << ui::box.v;
        ui::setColor(ui::C_WHITE);
        cout << fitTo(left, colW);
        ui::setColor(ui::C_MUTED);
        cout << " | ";
        ui::setColor(ui::C_WHITE);
        cout << fitTo(right, rightW);
        ui::setColor(ui::C_BORDER);
        cout << ui::box.v << "\n";
    }
    boxBottom(inner);
    cout << "\n";
    drawFooter("ESC / ENTER back to the main menu");
}

// Statistics is read-only: draw it, wait for any key, return.
static void statsScreen() {
    drawStats();
    ui::readKey();
}

// ------------------------------------------------------------
// Exit screen
// ------------------------------------------------------------

// Final screen shown after leaving the menu.
static void goodbye() {
    ui::clear();
    drawHeader("GOODBYE");
    int inner = innerWidth();

    cout << "\n";
    boxTop(inner);
    boxTextRow("  Thank you for riding with the Grenada Bus Platform.",
               inner, ui::C_WHITE);
    boxEmptyRow(inner);
    boxTextRow("  Structures demonstrated:", inner, ui::C_YELLOW);
    boxTextRow("     Graph       -  routes stored as ordered stop lists",
               inner, ui::C_DEFAULT);
    boxTextRow("     Hash Table  -  stop lookup by name",
               inner, ui::C_DEFAULT);
    boxTextRow("     Queue       -  first-in, first-out bus lines",
               inner, ui::C_DEFAULT);
    boxEmptyRow(inner);
    boxTextRow("  Press any key to close this window.", inner, ui::C_MUTED);
    boxBottom(inner);
    ui::readKey();
}

// ------------------------------------------------------------
// Main
//
// Order matters: fill the data first, set up the console, run the
// menu until the user exits, then restore the console before closing.
// ------------------------------------------------------------

int main() {
    buildDemo();     // load the 10 stops, 3 routes and 4 terminals
    ui::begin();     // size the window, hide cursor, pick box chars

    mainMenu();      // the interactive loop (returns on exit)
    goodbye();       // thank-you screen
    ui::end();       // restore colours / cursor / terminal mode
    return 0;
}




