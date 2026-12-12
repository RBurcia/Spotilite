// ============================================================================
// tests/nicolas_tests.cpp: unit tests for Nicolas's part of Spotilite
// ============================================================================
//
// WHAT THIS FILE IS
//   A standalone test program (it has its own main()) that checks every
//   feature of Nicolas's modules:
//     - Catalog (Loader.h/.cpp): CSV loading and error handling, lookup by
//       ID/title, the four browse orders, adding songs
//     - FavoritesBST: insert, search, A-Z traversal, every removal case,
//       copying/moving, and that no memory leaks
//     - Recommender: every autoplay step (greedy, BFS, catalog fallback,
//       reset) plus edge cases (empty catalog, one song, unknown seed, ...)
//     - GraphAdapter: that a graph written like THE SIMILARITYGRAPH CONTRACT
//       (Recommender.h) plugs into the Recommender correctly
//   It needs NONE of Roberto's code: the similarity graph is replaced by
//   MockGraph and the fake:: graphs, small fake graphs defined below.
//
// HOW TO RUN IT (from the project root folder)
//   mingw32-make test_nicolas      on Windows (PowerShell, cmd or Git Bash)
//   make test_nicolas              on Mac / Linux
// or compile it by hand:
//   g++ -std=c++17 -Wall -Wextra tests/nicolas_tests.cpp Loader.cpp FavoritesBST.cpp Recommender.cpp -o nicolas_tests
//   ./nicolas_tests [path/to/songs.csv]
// This file must be compiled TOGETHER with the three module .cpp files.
// Compiling it alone (which VS Code's Run button does by default) fails with
// "undefined reference to Catalog::..." linker errors.
//
// WHAT THE OUTPUT LOOKS LIKE
//   [catalog loading]
//     PASS  test_load_real_csv (327 checks)
//     ...
//   1211/1211 checks passed. ALL TESTS PASSED
// A failed check prints where it is and what was expected, for example:
//     FAIL tests/nicolas_tests.cpp:412: CHECK_EQ(catalog.size(), 50u)
//       actual:   49
//       expected: 50
// The program exits with 0 if everything passed and 1 otherwise, so the
// Makefile (and any script) can tell whether the tests passed.
//
// HOW THIS FILE IS ORGANIZED
//   1. A tiny test framework: CHECK / CHECK_EQ macros and RUN
//   2. Helpers: song/catalog builders, MockGraph, a small 8-song CSV
//   3. The tests, grouped by module (3a-3g)
//   4. main(): runs every test and prints the summary
//
// HOW TO ADD A TEST
//   1. Write a function:   static void test_something() { CHECK(...); }
//   2. Add  RUN(test_something);  to main() under the matching heading.
// ============================================================================

// assert() is switched off when NDEBUG is defined (some "release" builds do
// that). Undefining it guarantees the set-up checks in this file always run.
#undef NDEBUG
#include <cassert>

// "../" because this file is in tests/ and the headers are one folder up.
// That way the file compiles without needing an -I include-path flag.
#include "../FavoritesBST.h"
#include "../Loader.h"
#include "../Recommender.h"
#include "../Song.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>  // std::is_base_of (GraphAdapter checks)
#include <unordered_map>
#include <utility>      // std::pair
#include <vector>

// ============================================================================
// 1. MINI TEST FRAMEWORK
//
// The standard assert() stops the program at the first failure, so you only
// learn about one problem per run. These macros instead COUNT every check,
// print each failure with its file and line, and keep going, so one run shows
// every problem plus a final "X/Y checks passed" summary.
//
//   CHECK(condition)             passes if the condition is true
//   CHECK_EQ(actual, expected)   passes if actual == expected; on failure it
//                                also prints both values, which makes the
//                                problem much easier to see
//
// They are macros rather than functions so they can record the source text of
// the check (#cond turns the expression into a string) and the __FILE__ and
// __LINE__ where it was written.
//
// assert() is still used in a few places, but only to check a test's own
// SET-UP data (fixtures). If a fixture is broken, the tests built on it can't
// mean anything, so stopping immediately is the right call there.
// ============================================================================

static int g_checks = 0;    // how many CHECK / CHECK_EQ ran in total
static int g_failures = 0;  // how many of them failed
static std::string g_dataPath = "data/songs.csv";  // main() may change it (see the bottom)

// do { ... } while (0) makes the macro behave like ONE statement, so it's safe
// to write  if (x) CHECK(a); else CHECK(b);  without braces.

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failures;                                                        \
            std::cerr << "    FAIL " << __FILE__ << ":" << __LINE__ << ": " #cond \
                      << "\n";                                                   \
        }                                                                        \
    } while (0)

// The function behind CHECK_EQ. It's a template so it works with any two
// types that can be compared with == and printed with << (ints, sizes,
// strings, PickSource, ...). Compare sizes with unsigned literals such as 50u;
// otherwise the compiler warns about comparing signed and unsigned numbers.
template <typename A, typename B>
void checkEq(const A& actual, const B& expected, const char* actualExpr,
             const char* expectedExpr, const char* file, int line) {
    ++g_checks;
    if (!(actual == expected)) {
        ++g_failures;
        std::cerr << "    FAIL " << file << ":" << line << ": " << actualExpr
                  << " == " << expectedExpr << "\n      actual:   " << actual
                  << "\n      expected: " << expected << "\n";
    }
}
#define CHECK_EQ(actual, expected) \
    checkEq((actual), (expected), #actual, #expected, __FILE__, __LINE__)

// Lets CHECK_EQ print a PickSource by name ("GraphSearch") when a check fails.
std::ostream& operator<<(std::ostream& out, PickSource source) {
    switch (source) {
        case PickSource::None:            return out << "None";
        case PickSource::DirectNeighbor:  return out << "DirectNeighbor";
        case PickSource::GraphSearch:     return out << "GraphSearch";
        case PickSource::CatalogFallback: return out << "CatalogFallback";
        case PickSource::Replay:          return out << "Replay";
    }
    return out << "?";
}

// Runs one test function and prints PASS/FAIL plus how many checks it made.
// A test passes if none of the checks inside it failed. RUN(test_x) also
// passes the function's name as text (#test) so the output can show it.
static void runTest(const char* name, void (*test)()) {
    const int failuresBefore = g_failures;
    const int checksBefore = g_checks;
    test();
    std::cout << (g_failures == failuresBefore ? "  PASS  " : "  FAIL  ") << name
              << " (" << (g_checks - checksBefore) << " checks)\n";
}
#define RUN(test) runTest(#test, test)

// ============================================================================
// 2. HELPERS: small tools the tests share
// ============================================================================

// True if `needle` appears anywhere in `haystack` (used to check messages).
static bool has(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

// Just the titles (or IDs) of a list of songs, so a whole order can be
// compared with a single == against the expected list.
static std::vector<std::string> titlesOf(const std::vector<Song>& songs) {
    std::vector<std::string> out;
    for (const Song& s : songs) out.push_back(s.title);
    return out;
}

static std::vector<std::string> idsOf(const std::vector<Song>& songs) {
    std::vector<std::string> out;
    for (const Song& s : songs) out.push_back(s.id);
    return out;
}

// A minimal valid song, for tests where only the ID and title matter.
static Song makeSong(const std::string& id, const std::string& title,
                     const std::string& artist = "Test Artist") {
    Song s;
    s.id = id;
    s.title = title;
    s.artist = artist;
    s.album = "Test Album";
    s.genre = "pop";
    s.tags = {"a", "b", "c"};
    s.year = 2000;
    s.bpm = 120;
    return s;
}

// Builds a catalog from CSV text held in memory, so tests don't need extra
// files. The assert stops the run if the test's own CSV is invalid.
static Catalog loadCatalogFromText(const std::string& csv) {
    Catalog catalog;
    std::istringstream in(csv);
    const LoadResult result = catalog.loadFromStream(in);
    assert(result.ok && result.skipped == 0);  // test fixtures must be valid
    return catalog;
}

// Loads the real data/songs.csv (location from g_dataPath).
static Catalog loadRealCatalog() {
    Catalog catalog;
    const LoadResult result = catalog.loadFromFile(g_dataPath);
    assert(result.ok && "data/songs.csv must load; run tests from the project root");
    return catalog;
}

// MockGraph: a stand-in ("mock") for Roberto's SimilarityGraph.
// It implements the same GraphView interface the Recommender uses, so the
// Recommender can't tell the difference. Each test builds exactly the graph
// it needs, edge by edge, so the correct answer is known in advance.
// Stored as an adjacency list: song ID -> list of (neighbor ID, score).
//   addEdge          adds the edge in both directions (an undirected graph,
//                    like a real similarity graph: A is like B, B is like A)
//   addDirectedEdge  adds one direction only; used to create odd edges
//                    (self-loops, unknown IDs) that buggy graph data might have
class MockGraph : public GraphView {
public:
    void addEdge(const std::string& a, const std::string& b, double score) {
        adjacency_[a].push_back({b, score});
        adjacency_[b].push_back({a, score});
    }
    void addDirectedEdge(const std::string& from, const std::string& to, double score) {
        adjacency_[from].push_back({to, score});
    }
    std::vector<WeightedEdge> neighborsOf(const std::string& songId) const override {
        const auto it = adjacency_.find(songId);
        return it == adjacency_.end() ? std::vector<WeightedEdge>{} : it->second;
    }

private:
    std::unordered_map<std::string, std::vector<WeightedEdge>> adjacency_;
};

// Builds a realistic graph over the real catalog using a simple, test-only
// scoring rule (NOT Roberto's algorithm): +3 same artist, +2 same genre,
// +1 per shared tag. Every pair of songs that scores above 0 gets an edge.
// Example: Blinding Lights vs Save Your Tears = 3 (artist) + 2 (pop)
// + 2 (retro, synth) = 7. Checking every pair is O(n^2), fine for 50 songs.
static MockGraph buildTagGraph(const Catalog& catalog) {
    MockGraph graph;
    const std::vector<Song>& songs = catalog.songs();
    for (std::size_t i = 0; i < songs.size(); ++i) {
        for (std::size_t j = i + 1; j < songs.size(); ++j) {
            const Song& a = songs[i];
            const Song& b = songs[j];
            double score = 0;
            if (a.artist == b.artist) score += 3;
            if (a.genre == b.genre) score += 2;
            for (const std::string& tag : a.tags) {
                if (std::find(b.tags.begin(), b.tags.end(), tag) != b.tags.end()) score += 1;
            }
            if (score > 0) graph.addEdge(a.id, b.id, score);
        }
    }
    return graph;
}

// Small 8-song catalog for the Recommender tests. Simple IDs (S001-S008)
// and titles (Alpha, Bravo, ...) keep expected results easy to read. Each test
// builds its own MockGraph on top of it.
static const char* const kSmallCsv =
    "id,title,artist,album,genre,tags,year,bpm\n"
    "S001,Alpha,Artist One,Album,pop,upbeat;retro;synth,2020,120\n"
    "S002,Bravo,Artist One,Album,pop,upbeat;retro;night,2020,118\n"
    "S003,Charlie,Artist Two,Album,rock,guitar;retro;driving,2010,130\n"
    "S004,Delta,Artist Three,Album,pop,synth;night;chill,2015,100\n"
    "S005,Echo,Artist Four,Album,jazz,smooth;cool;night,1960,90\n"
    "S006,Foxtrot,Artist Five,Album,rock,guitar;driving;anthem,2005,140\n"
    "S007,Golf,Artist Six,Album,folk,acoustic;chill;storytelling,2012,80\n"
    "S008,Hotel,Artist Seven,Album,metal,heavy;fast;riff,1986,200\n";

// ============================================================================
// 3a. TESTS: text helpers (the loader:: namespace)
// ============================================================================

// The small building blocks on their own: trimming, lowercasing, title
// normalization, case-insensitive ordering, tag parsing, safe int parsing and
// CSV splitting, including edge cases (empty strings, overflow, unclosed
// quotes). Everything else is built on these, so they're checked first.
static void test_text_helpers() {
    CHECK_EQ(loader::trim("  a b \t\n"), std::string("a b"));
    CHECK_EQ(loader::trim(""), std::string(""));
    CHECK_EQ(loader::trim("   "), std::string(""));
    CHECK_EQ(loader::toLower("AbC-1"), std::string("abc-1"));
    CHECK_EQ(loader::normalizeTitle("  Blinding   LIGHTS \t"), std::string("blinding lights"));

    CHECK(loader::titleLess("apple", "Banana"));
    CHECK(!loader::titleLess("Banana", "apple"));
    CHECK(loader::titleLess("Back in Black", "bad guy"));
    CHECK(!loader::titleLess("ABC", "abc"));
    CHECK(!loader::titleLess("abc", "ABC"));

    CHECK(loader::parseTags("Upbeat; retro;;driving;UPBEAT; ") ==
          (std::vector<std::string>{"upbeat", "retro", "driving"}));
    CHECK(loader::parseTags("").empty());
    CHECK(loader::normalizeTags({"  Chill ", "chill", "", "Lo  Fi"}) ==
          (std::vector<std::string>{"chill", "lo fi"}));

    int value = 99;
    CHECK(loader::parseInt("42", value));
    CHECK_EQ(value, 42);
    CHECK(loader::parseInt(" -7 ", value));
    CHECK_EQ(value, -7);
    value = 99;
    CHECK(!loader::parseInt("", value));
    CHECK(!loader::parseInt("12abc", value));
    CHECK(!loader::parseInt("abc", value));
    CHECK(!loader::parseInt("+5", value));
    CHECK(!loader::parseInt("4 2", value));
    CHECK(!loader::parseInt("99999999999", value));  // overflow
    CHECK_EQ(value, 99);                             // unchanged on failure

    std::vector<std::string> fields;
    CHECK(loader::splitCsvLine("a,\"b, c\",d", fields));
    CHECK(fields == (std::vector<std::string>{"a", "b, c", "d"}));
    CHECK(loader::splitCsvLine("\"say \"\"hi\"\"\",x", fields));
    CHECK(fields == (std::vector<std::string>{"say \"hi\"", "x"}));
    CHECK(loader::splitCsvLine("a,,", fields));
    CHECK(fields == (std::vector<std::string>{"a", "", ""}));
    CHECK(loader::splitCsvLine("", fields));
    CHECK_EQ(fields.size(), 1u);
    CHECK(!loader::splitCsvLine("\"never closed,x", fields));

    Song s = makeSong("S001", "Blinding Lights", "The Weeknd");
    s.album = "After Hours";
    s.year = 2019;
    s.bpm = 171;
    CHECK_EQ(loader::describeSong(s),
             std::string("Blinding Lights - The Weeknd (After Hours, 2019) [pop, 171 BPM]"));
}

// ============================================================================
// 3b. TESTS: Catalog loading (Loader.cpp)
// ============================================================================

// Loads the real data/songs.csv and checks that:
//   - all 50 rows load with no errors, and IDs are unique and in file order
//   - every song has at least 3 tags and a valid year and bpm
//   - both hash maps (by ID and by title) find every song
//   - specific fields were parsed right (S001), including quoted fields that
//     contain commas (S007's album, S042's title and album)
//   - title lookup ignores case and extra spaces
static void test_load_real_csv() {
    Catalog catalog;
    const LoadResult result = catalog.loadFromFile(g_dataPath);
    CHECK(result.ok);
    CHECK_EQ(result.loaded, 50u);
    CHECK_EQ(result.skipped, 0u);
    CHECK(result.errors.empty());
    for (const std::string& e : result.errors) std::cerr << "    load error: " << e << "\n";
    CHECK_EQ(catalog.size(), 50u);
    CHECK(!catalog.empty());

    // Insertion order is preserved.
    CHECK_EQ(catalog.songs().front().id, std::string("S001"));
    CHECK_EQ(catalog.songs().back().id, std::string("S050"));

    // Every song is well-formed, has >= 3 tags, and is reachable through
    // both hash maps.
    std::set<std::string> ids;
    std::set<std::string> genres;
    for (const Song& s : catalog.songs()) {
        ids.insert(s.id);
        genres.insert(s.genre);
        CHECK(s.tags.size() >= 3);
        CHECK(!s.title.empty() && !s.artist.empty() && !s.album.empty());
        CHECK(s.year >= Catalog::kMinYear && s.year <= Catalog::kMaxYear);
        CHECK(s.bpm >= Catalog::kMinBpm && s.bpm <= Catalog::kMaxBpm);
        CHECK(catalog.findById(s.id) != nullptr);
        CHECK(catalog.findByTitle(s.title) != nullptr &&
              catalog.findByTitle(s.title)->id == s.id);
    }
    CHECK_EQ(ids.size(), 50u);
    CHECK(genres.size() >= 8);  // varied catalog

    // Field and tag parsing.
    const Song* first = catalog.findById("S001");
    CHECK(first != nullptr);
    if (first != nullptr) {
        CHECK_EQ(first->title, std::string("Blinding Lights"));
        CHECK_EQ(first->artist, std::string("The Weeknd"));
        CHECK_EQ(first->album, std::string("After Hours"));
        CHECK_EQ(first->genre, std::string("pop"));
        CHECK(first->tags ==
              (std::vector<std::string>{"upbeat", "retro", "driving", "synth", "night"}));
        CHECK_EQ(first->year, 2019);
        CHECK_EQ(first->bpm, 171);
    }

    // Quoted fields that contain commas.
    const Song* badGuy = catalog.findById("S007");
    CHECK(badGuy != nullptr && badGuy->album == "When We All Fall Asleep, Where Do We Go?");
    const Song* roads = catalog.findById("S042");
    CHECK(roads != nullptr && roads->title == "Take Me Home, Country Roads");
    CHECK(roads != nullptr && roads->album == "Poems, Prayers & Promises");

    // O(1) case- and whitespace-insensitive title lookup.
    const Song* byTitle = catalog.findByTitle("  BLINDING   lights ");
    CHECK(byTitle != nullptr && byTitle->id == "S001");
    CHECK(catalog.findByTitle("Not A Real Song") == nullptr);
    CHECK(catalog.findById("S999") == nullptr);
    CHECK(catalog.containsId("S050"));
    CHECK(!catalog.containsId("S051"));
    CHECK_EQ(catalog.peekNextId(), std::string("S051"));
}

// A file that doesn't exist must fail cleanly: ok == false, an error that
// names the file, and an empty catalog (loading replaces the old contents,
// even when it fails).
static void test_load_missing_file() {
    Catalog catalog = loadRealCatalog();
    const LoadResult result = catalog.loadFromFile("data/this_file_does_not_exist.csv");
    CHECK(!result.ok);
    CHECK_EQ(result.loaded, 0u);
    CHECK_EQ(result.errors.size(), 1u);
    CHECK(!result.errors.empty() && has(result.errors[0], "this_file_does_not_exist.csv"));
    CHECK(catalog.empty());  // a failed load leaves the catalog empty
    CHECK_EQ(catalog.peekNextId(), std::string("S001"));
}

// CSV text with one problem per line (the comment on each line says what's
// wrong). Every bad row must be skipped with a message naming its line number,
// while the 3 good rows still load correctly: S001 (mixed-case genre/tags),
// S010 (extra spaces everywhere and a Windows line ending) and S011 (a quoted
// title containing a comma and escaped "" quotes).
static void test_load_malformed_rows() {
    const std::string csv =
        "id,title,artist,album,genre,tags,year,bpm\n"                                      // 1
        "S001,Good Song,Artist,Album,Pop,Upbeat; Retro ;driving,2001,120\n"                // 2 ok
        "\n"                                                                                // 3 blank
        "S002,Too Few Fields,Artist,Album,pop\n"                                           // 4
        "S003,Bad Year,Artist,Album,pop,a;b;c,19x9,120\n"                                  // 5
        "S004,Bad Bpm,Artist,Album,pop,a;b;c,2001,fast\n"                                  // 6
        "S005,,Artist,Album,pop,a;b;c,2001,120\n"                                          // 7
        "S001,Duplicate Id,Artist,Album,pop,a;b;c,2001,120\n"                              // 8
        "S006,  GOOD   song ,Other,Album,pop,a;b;c,2001,120\n"                             // 9
        "S007,\"Unclosed, Quote,Artist,Album,pop,a;b;c,2001,120\n"                         // 10
        "S008,Year Range,Artist,Album,pop,a;b;c,1850,120\n"                                // 11
        "S009,Bpm Range,Artist,Album,pop,a;b;c,2001,0\n"                                   // 12
        "  S010 , Padded Song , Padded Artist , Album ,  ROCK , x ; y ;z , 1999 , 90 \r\n" // 13 ok
        "S011,\"Quoted \"\"Title\"\", Here\",Artist,Album,jazz,a;b;c,1960,100\n"            // 14 ok
        "S012,Extra,Field,Artist,Album,pop,a;b;c,2001,120\n"                               // 15
        "S013,Big Number,Artist,Album,pop,a;b;c,99999999999,120\n";                        // 16

    Catalog catalog;
    std::istringstream in(csv);
    const LoadResult result = catalog.loadFromStream(in);
    CHECK(result.ok);  // bad rows are skipped, the file itself is fine
    CHECK_EQ(result.loaded, 3u);
    CHECK_EQ(result.skipped, 11u);
    CHECK_EQ(result.errors.size(), 11u);
    CHECK_EQ(catalog.size(), 3u);
    if (result.errors.size() == 11u) {
        CHECK(has(result.errors[0], "line 4") && has(result.errors[0], "found 5"));
        CHECK(has(result.errors[1], "line 5") && has(result.errors[1], "year"));
        CHECK(has(result.errors[2], "line 6") && has(result.errors[2], "bpm"));
        CHECK(has(result.errors[3], "line 7") && has(result.errors[3], "title is empty"));
        CHECK(has(result.errors[4], "line 8") && has(result.errors[4], "duplicate id"));
        CHECK(has(result.errors[5], "line 9") && has(result.errors[5], "already exists"));
        CHECK(has(result.errors[6], "line 10") && has(result.errors[6], "unterminated"));
        CHECK(has(result.errors[7], "line 11") && has(result.errors[7], "1850"));
        CHECK(has(result.errors[8], "line 12") && has(result.errors[8], "bpm"));
        CHECK(has(result.errors[9], "line 15"));
        CHECK(has(result.errors[10], "line 16"));
    }

    const Song* good = catalog.findById("S001");
    CHECK(good != nullptr && good->genre == "pop");  // genre lowercased
    CHECK(good != nullptr &&
          good->tags == (std::vector<std::string>{"upbeat", "retro", "driving"}));

    const Song* padded = catalog.findById("S010");  // everything trimmed
    CHECK(padded != nullptr);
    if (padded != nullptr) {
        CHECK_EQ(padded->title, std::string("Padded Song"));
        CHECK_EQ(padded->artist, std::string("Padded Artist"));
        CHECK_EQ(padded->genre, std::string("rock"));
        CHECK(padded->tags == (std::vector<std::string>{"x", "y", "z"}));
        CHECK_EQ(padded->year, 1999);
        CHECK_EQ(padded->bpm, 90);
    }
    const Song* quoted = catalog.findById("S011");
    CHECK(quoted != nullptr && quoted->title == "Quoted \"Title\", Here");

    // Next ID continues after the highest loaded ID (S011).
    CHECK_EQ(catalog.peekNextId(), std::string("S012"));
}

// The header row: a byte-order mark, CRLF line endings and odd spacing or
// capitalization are accepted; a wrong, missing or empty header fails the
// load; a file with only the header loads 0 songs successfully; and loading
// again replaces whatever was loaded before.
static void test_load_header_edge_cases() {
    Catalog catalog;
    {
        // UTF-8 BOM + Windows line endings + header with odd case/spacing.
        std::istringstream in("\xEF\xBB\xBF ID , Title,ARTIST,album,genre,tags,year,bpm\r\n"
                              "S001,Song,Artist,Album,pop,a;b;c,2000,100\r\n");
        const LoadResult r = catalog.loadFromStream(in);
        CHECK(r.ok);
        CHECK_EQ(r.loaded, 1u);
        CHECK(catalog.findByTitle("song") != nullptr);
    }
    {
        std::istringstream in("title,id,artist,album,genre,tags,year,bpm\n"
                              "Song,S001,Artist,Album,pop,a;b;c,2000,100\n");
        const LoadResult r = catalog.loadFromStream(in);
        CHECK(!r.ok);
        CHECK(!r.errors.empty() && has(r.errors[0], "header"));
        CHECK(catalog.empty());
    }
    {
        std::istringstream in("S001,Song,Artist,Album,pop,a;b;c,2000,100\n");  // no header
        CHECK(!catalog.loadFromStream(in).ok);
    }
    {
        std::istringstream in("");
        const LoadResult r = catalog.loadFromStream(in);
        CHECK(!r.ok);
        CHECK(!r.errors.empty() && has(r.errors[0], "empty"));
    }
    {
        std::istringstream in("\n   \n\n");
        CHECK(!catalog.loadFromStream(in).ok);
    }
    {
        std::istringstream in("id,title,artist,album,genre,tags,year,bpm\n");
        const LoadResult r = catalog.loadFromStream(in);
        CHECK(r.ok);
        CHECK_EQ(r.loaded, 0u);
        CHECK(catalog.empty());
    }
    {
        // Loading replaces the previous contents.
        catalog = loadRealCatalog();
        std::istringstream in("id,title,artist,album,genre,tags,year,bpm\n"
                              "S001,Only Song,Artist,Album,pop,a;b;c,2000,100\n");
        CHECK(catalog.loadFromStream(in).ok);
        CHECK_EQ(catalog.size(), 1u);
        CHECK(catalog.findByTitle("Blinding Lights") == nullptr);
    }
}

// ============================================================================
// 3c. TESTS: Catalog browsing (the four sort orders)
// ============================================================================

// The four browse orders on the real catalog:
//   oldest = file order; newest = exactly the reverse;
//   A-Z = sorted ignoring case (lowercase "bad guy" lands among the B's);
//   Z-A = exactly the reverse of A-Z.
// Also: browse() picks the right function, browsing doesn't reorder the
// catalog itself, the printed table, and an empty catalog.
static void test_browse_orders() {
    const Catalog catalog = loadRealCatalog();

    const std::vector<Song> oldest = catalog.oldestAdded();
    CHECK_EQ(oldest.size(), 50u);
    CHECK(idsOf(oldest) == idsOf(catalog.songs()));
    CHECK_EQ(oldest.front().id, std::string("S001"));
    CHECK_EQ(oldest.back().id, std::string("S050"));

    const std::vector<Song> newest = catalog.newestAdded();
    CHECK_EQ(newest.size(), 50u);
    CHECK_EQ(newest.front().id, std::string("S050"));
    CHECK_EQ(newest.back().id, std::string("S001"));
    std::vector<std::string> reversedOldest = idsOf(oldest);
    std::reverse(reversedOldest.begin(), reversedOldest.end());
    CHECK(idsOf(newest) == reversedOldest);

    const std::vector<Song> az = catalog.titleAZ();
    CHECK_EQ(az.size(), 50u);
    CHECK_EQ(az.front().title, std::string("Alright"));
    CHECK_EQ(az.back().title, std::string("Uptown Funk"));
    for (std::size_t i = 1; i < az.size(); ++i) {
        CHECK(!loader::titleLess(az[i].title, az[i - 1].title));  // non-decreasing
    }
    // Case-insensitive: lowercase "bad guy" sorts between "Back in Black" and
    // "Blinding Lights", not after every capitalized title.
    const std::vector<std::string> azTitles = titlesOf(az);
    const auto badGuy = std::find(azTitles.begin(), azTitles.end(), "bad guy");
    CHECK(badGuy != azTitles.end() && badGuy != azTitles.begin());
    if (badGuy != azTitles.end() && badGuy != azTitles.begin()) {
        CHECK_EQ(*(badGuy - 1), std::string("Back in Black"));
        CHECK_EQ(*(badGuy + 1), std::string("Blinding Lights"));
    }

    const std::vector<Song> za = catalog.titleZA();
    CHECK_EQ(za.size(), 50u);
    CHECK_EQ(za.front().title, std::string("Uptown Funk"));
    CHECK_EQ(za.back().title, std::string("Alright"));
    std::vector<std::string> reversedAz = azTitles;
    std::reverse(reversedAz.begin(), reversedAz.end());
    CHECK(titlesOf(za) == reversedAz);

    // browse(order) dispatches to the matching function.
    CHECK(idsOf(catalog.browse(BrowseOrder::NewestAdded)) == idsOf(newest));
    CHECK(idsOf(catalog.browse(BrowseOrder::OldestAdded)) == idsOf(oldest));
    CHECK(idsOf(catalog.browse(BrowseOrder::TitleAZ)) == idsOf(az));
    CHECK(idsOf(catalog.browse(BrowseOrder::TitleZA)) == idsOf(za));

    // Browsing doesn't reorder the catalog itself.
    CHECK_EQ(catalog.songs().front().id, std::string("S001"));

    // Printing.
    std::ostringstream out;
    catalog.printBrowse(out, BrowseOrder::TitleAZ);
    const std::string text = out.str();
    CHECK(has(text, "Title A-Z (50 songs)"));
    CHECK(has(text, "Alright") && has(text, "Uptown Funk"));
    CHECK(text.find("Alright") < text.find("Uptown Funk"));

    // An empty catalog browses to empty lists.
    const Catalog empty;
    CHECK(empty.newestAdded().empty() && empty.oldestAdded().empty());
    CHECK(empty.titleAZ().empty() && empty.titleZA().empty());
    std::ostringstream emptyOut;
    Catalog::printSongs(emptyOut, {});
    CHECK(has(emptyOut.str(), "no songs"));
}

// ============================================================================
// 3d. TESTS: Catalog adding songs (addSong)
// ============================================================================

// addSong(): a valid song gets ID S051, is cleaned (title trimmed, genre
// lowercased, duplicate/empty tags removed) and appears in the vector and
// both hash maps; the next one gets S052. Ten kinds of bad input are each
// rejected with a matching error message, without changing the catalog or
// using up an ID. Adding to an empty catalog starts at S001.
static void test_add_song() {
    Catalog catalog = loadRealCatalog();

    const AddSongResult added = catalog.addSong(
        "  Electric Feel ", "MGMT", "Oracular Spectacular", " Indie ",
        {"Groovy", " psychedelic ", "groovy", "", "falsetto"}, 2008, 103);
    CHECK(added.ok);
    CHECK(added.error.empty());
    CHECK_EQ(added.song.id, std::string("S051"));
    CHECK_EQ(added.song.title, std::string("Electric Feel"));  // trimmed
    CHECK_EQ(added.song.genre, std::string("indie"));          // normalized
    CHECK(added.song.tags == (std::vector<std::string>{"groovy", "psychedelic", "falsetto"}));
    CHECK_EQ(catalog.size(), 51u);

    // The vector and both hash maps are updated.
    CHECK_EQ(catalog.songs().back().id, std::string("S051"));
    CHECK(catalog.findById("S051") != nullptr);
    CHECK(catalog.findByTitle("electric feel") != nullptr &&
          catalog.findByTitle("electric feel")->id == "S051");
    CHECK_EQ(catalog.newestAdded().front().id, std::string("S051"));
    CHECK_EQ(catalog.oldestAdded().back().id, std::string("S051"));
    CHECK_EQ(catalog.peekNextId(), std::string("S052"));

    const AddSongResult second =
        catalog.addSong("Kids", "MGMT", "Oracular Spectacular", "indie", {"synth"}, 2007, 123);
    CHECK(second.ok && second.song.id == "S052");

    // Invalid input is rejected without touching the catalog.
    struct BadInput {
        const char* title;
        const char* artist;
        const char* genre;
        int year;
        int bpm;
        const char* expectInError;
    };
    const BadInput bad[] = {
        {"", "Artist", "pop", 2000, 100, "title"},
        {"   ", "Artist", "pop", 2000, 100, "title"},
        {"New Song", "", "pop", 2000, 100, "artist"},
        {"New Song", "Artist", "  ", 2000, 100, "genre"},
        {"blinding LIGHTS", "Someone Else", "pop", 2000, 100, "already exists"},
        {"New Song", "Artist", "pop", 1800, 100, "year"},
        {"New Song", "Artist", "pop", 2200, 100, "year"},
        {"New Song", "Artist", "pop", 2000, 0, "bpm"},
        {"New Song", "Artist", "pop", 2000, -5, "bpm"},
        {"New Song", "Artist", "pop", 2000, 999, "bpm"},
    };
    for (const BadInput& b : bad) {
        const AddSongResult r = catalog.addSong(b.title, b.artist, "Album", b.genre, {"x"}, b.year, b.bpm);
        CHECK(!r.ok);
        CHECK(has(r.error, b.expectInError));
    }
    CHECK_EQ(catalog.size(), 52u);
    CHECK_EQ(catalog.peekNextId(), std::string("S053"));  // no IDs burned by rejects

    // Adding to an empty catalog starts at S001; album and tags are optional.
    Catalog fresh;
    const AddSongResult firstEver = fresh.addSong("First", "Artist", "", "pop", {}, 2000, 100);
    CHECK(firstEver.ok && firstEver.song.id == "S001");
    CHECK_EQ(fresh.size(), 1u);
}

// ============================================================================
// 3e. TESTS: FavoritesBST
// ============================================================================

// The 9-song tree used by several BST tests. Inserting the titles in this
// exact order always produces the shape below (height 4), so each removal
// test knows which case (0, 1 or 2 children) it is exercising.
/* Builds:            Mango
                    /       \
                 Fig         Tangerine
                /   \        /       \
           Cherry  Honeydew Peach    Watermelon
            /                  \
         Apple                Raspberry
*/
static FavoritesBST buildFruitTree() {
    FavoritesBST tree;
    const char* const order[] = {"Mango", "Fig", "Tangerine", "Cherry", "Honeydew",
                                 "Peach", "Watermelon", "Apple", "Raspberry"};
    int n = 1;
    for (const char* title : order) {
        const bool inserted = tree.insert(makeSong("F" + std::to_string(n++), title));
        assert(inserted);
        (void)inserted;
    }
    return tree;
}

// Every operation on an empty tree is safe and gives a sensible "nothing here" answer.
static void test_bst_empty() {
    FavoritesBST tree;
    CHECK(tree.isEmpty());
    CHECK_EQ(tree.size(), 0u);
    CHECK_EQ(tree.height(), 0);
    CHECK(tree.search("Anything") == nullptr);
    CHECK(!tree.contains("Anything"));
    CHECK(!tree.remove("Anything"));
    CHECK(tree.inOrder().empty());
    std::ostringstream out;
    tree.printInOrder(out);
    CHECK(has(out.str(), "no favorites"));
}

// The fruit tree: size and height, in-order traversal is A-Z whatever the
// insertion order, search ignores case and spaces, and duplicate or blank
// titles are rejected without changing the tree.
static void test_bst_insert_search_inorder() {
    FavoritesBST tree = buildFruitTree();
    CHECK_EQ(tree.size(), 9u);
    CHECK(!tree.isEmpty());
    CHECK_EQ(tree.height(), 4);

    // In-order traversal is A-Z even though insertion order wasn't.
    CHECK(titlesOf(tree.inOrder()) ==
          (std::vector<std::string>{"Apple", "Cherry", "Fig", "Honeydew", "Mango", "Peach",
                                    "Raspberry", "Tangerine", "Watermelon"}));

    // Case-insensitive search returns the stored record.
    const Song* peach = tree.search("  pEaCh ");
    CHECK(peach != nullptr && peach->title == "Peach" && peach->id == "F6");
    CHECK(tree.contains("RASPBERRY"));
    CHECK(tree.search("Kiwi") == nullptr);

    // Duplicates (by title, ignoring case) are rejected.
    CHECK(!tree.insert(makeSong("X1", "mango")));
    CHECK(!tree.insert(makeSong("X2", "  MANGO ")));
    CHECK_EQ(tree.size(), 9u);
    CHECK(tree.search("Mango") != nullptr && tree.search("Mango")->id == "F1");

    // Blank titles are rejected.
    CHECK(!tree.insert(makeSong("X3", "   ")));
    CHECK_EQ(tree.size(), 9u);

    std::ostringstream out;
    tree.printInOrder(out);
    const std::string text = out.str();
    CHECK(has(text, "Favorites A-Z (9)"));
    CHECK(text.find("Apple") < text.find("Mango") && text.find("Mango") < text.find("Watermelon"));
}

// Removes nodes from the fruit tree one at a time, covering every case:
// a leaf, a node with only a left child, a node with only a right child,
// a node with two children, and the root (with two children, then with one,
// then alone). After each removal the in-order list must still be complete
// and sorted, and nodes that moved up must still hold the right song.
static void test_bst_remove_cases() {
    FavoritesBST tree = buildFruitTree();

    // Leaf (0 children).
    CHECK(tree.remove("Honeydew"));
    CHECK_EQ(tree.size(), 8u);
    CHECK(!tree.contains("Honeydew"));
    CHECK(titlesOf(tree.inOrder()) ==
          (std::vector<std::string>{"Apple", "Cherry", "Fig", "Mango", "Peach", "Raspberry",
                                    "Tangerine", "Watermelon"}));

    // One child on the left (Cherry -> Apple); case-insensitive title.
    CHECK(tree.remove("cherry"));
    CHECK_EQ(tree.size(), 7u);
    CHECK(tree.contains("Apple"));
    CHECK(titlesOf(tree.inOrder()) ==
          (std::vector<std::string>{"Apple", "Fig", "Mango", "Peach", "Raspberry", "Tangerine",
                                    "Watermelon"}));

    // One child on the right (Peach -> Raspberry).
    CHECK(tree.remove("PEACH"));
    CHECK_EQ(tree.size(), 6u);
    CHECK(tree.contains("Raspberry"));
    CHECK_EQ(tree.height(), 3);
    CHECK(titlesOf(tree.inOrder()) ==
          (std::vector<std::string>{"Apple", "Fig", "Mango", "Raspberry", "Tangerine",
                                    "Watermelon"}));

    // Two children (Tangerine: Raspberry / Watermelon).
    CHECK(tree.remove("Tangerine"));
    CHECK_EQ(tree.size(), 5u);
    CHECK(titlesOf(tree.inOrder()) ==
          (std::vector<std::string>{"Apple", "Fig", "Mango", "Raspberry", "Watermelon"}));
    const Song* watermelon = tree.search("Watermelon");  // data moved up intact
    CHECK(watermelon != nullptr && watermelon->id == "F7");

    // Root with two children (Mango): its successor Raspberry becomes the root.
    CHECK(tree.remove("Mango"));
    CHECK_EQ(tree.size(), 4u);
    CHECK(titlesOf(tree.inOrder()) ==
          (std::vector<std::string>{"Apple", "Fig", "Raspberry", "Watermelon"}));
    const Song* raspberry = tree.search("Raspberry");
    CHECK(raspberry != nullptr && raspberry->id == "F9");
    CHECK_EQ(tree.height(), 3);

    // Missing title.
    CHECK(!tree.remove("Kiwi"));
    CHECK_EQ(tree.size(), 4u);

    // Remove the rest, including a root with one child and a lone root.
    CHECK(tree.remove("Apple"));
    CHECK(tree.remove("Fig"));
    CHECK(tree.remove("Raspberry"));  // root with one child (Watermelon)
    CHECK_EQ(tree.size(), 1u);
    CHECK(tree.remove("Watermelon"));  // lone root
    CHECK(tree.isEmpty());
    CHECK_EQ(tree.height(), 0);
    CHECK(!tree.remove("Watermelon"));

    // Still usable after being emptied.
    CHECK(tree.insert(makeSong("Z1", "Zucchini")));
    CHECK_EQ(tree.size(), 1u);
}

// Rule of Five: a copy is fully independent of the original (changing one
// doesn't affect the other), assignment replaces the old contents,
// self-assignment is harmless, and moving hands the nodes over and leaves the
// source empty but still usable.
static void test_bst_copy_and_move() {
    FavoritesBST original;
    original.insert(makeSong("S1", "Gamma"));
    original.insert(makeSong("S2", "Alpha"));
    original.insert(makeSong("S3", "Beta"));

    // Copy constructor: deep copy, independent nodes.
    FavoritesBST copy(original);
    CHECK_EQ(copy.size(), 3u);
    CHECK(titlesOf(copy.inOrder()) == titlesOf(original.inOrder()));
    CHECK(copy.search("Alpha") != original.search("Alpha"));  // different nodes
    copy.remove("Alpha");
    copy.insert(makeSong("S4", "Delta"));
    CHECK_EQ(original.size(), 3u);
    CHECK(original.contains("Alpha"));
    CHECK(!original.contains("Delta"));

    // Copy assignment replaces old contents.
    FavoritesBST assigned;
    assigned.insert(makeSong("S9", "Omega"));
    assigned = original;
    CHECK_EQ(assigned.size(), 3u);
    CHECK(!assigned.contains("Omega"));
    CHECK(titlesOf(assigned.inOrder()) == (std::vector<std::string>{"Alpha", "Beta", "Gamma"}));

    // Self-assignment is a no-op.
    FavoritesBST& alias = assigned;
    assigned = alias;
    CHECK_EQ(assigned.size(), 3u);
    CHECK(assigned.contains("Beta"));

    // Move constructor takes the nodes; the source is left empty and usable.
    FavoritesBST moved(std::move(copy));
    CHECK_EQ(moved.size(), 3u);
    CHECK(moved.contains("Delta"));
    CHECK(copy.isEmpty());  // NOLINT(bugprone-use-after-move): checking moved-from state
    CHECK(copy.insert(makeSong("S5", "Epsilon")));

    // Move assignment frees the old contents and takes the new ones.
    FavoritesBST target;
    target.insert(makeSong("S6", "Zeta"));
    target = std::move(moved);
    CHECK_EQ(target.size(), 3u);
    CHECK(!target.contains("Zeta"));
    CHECK(moved.isEmpty());  // NOLINT(bugprone-use-after-move)

    // Copies of an empty tree.
    const FavoritesBST empty;
    FavoritesBST emptyCopy(empty);
    CHECK(emptyCopy.isEmpty());
}

// All 50 real songs inserted in a shuffled (but repeatable, fixed-seed)
// order: the in-order traversal must match std::sort's A-Z order exactly.
// Then half are removed and the rest must stay sorted and searchable.
static void test_bst_bulk_with_catalog() {
    const Catalog catalog = loadRealCatalog();
    std::vector<Song> shuffled = catalog.songs();
    std::mt19937 rng(210);  // fixed seed so the test is reproducible
    std::shuffle(shuffled.begin(), shuffled.end(), rng);

    FavoritesBST tree;
    for (const Song& s : shuffled) CHECK(tree.insert(s));
    CHECK_EQ(tree.size(), 50u);
    const std::vector<std::string> expected = titlesOf(catalog.titleAZ());
    CHECK(titlesOf(tree.inOrder()) == expected);  // same order as std::sort A-Z
    CHECK(tree.height() < 50);                    // random order => not a linked list

    // Remove every other title; the rest stay sorted and searchable.
    std::vector<std::string> remaining;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (i % 2 == 0) {
            CHECK(tree.remove(expected[i]));
        } else {
            remaining.push_back(expected[i]);
        }
    }
    CHECK_EQ(tree.size(), 25u);
    CHECK(titlesOf(tree.inOrder()) == remaining);
    for (const std::string& title : remaining) CHECK(tree.contains(title));

    tree.clear();
    CHECK(tree.isEmpty());
    CHECK(tree.inOrder().empty());
}

// Memory-leak check. FavoritesBST::liveNodeCount() is the number of nodes
// currently allocated across all trees. Every node a tree allocates must get
// freed: by remove(), clear(), the destructor, and the old contents in
// copy/move assignment. The count is checked after each step, and must be
// back to exactly 0 once every tree has gone out of scope.
static void test_bst_no_leaks() {
    CHECK_EQ(FavoritesBST::liveNodeCount(), 0u);  // earlier tests' trees are all gone
    {
        FavoritesBST a = buildFruitTree();
        CHECK_EQ(FavoritesBST::liveNodeCount(), 9u);

        FavoritesBST b(a);  // deep copy allocates its own 9 nodes
        CHECK_EQ(FavoritesBST::liveNodeCount(), 18u);

        b.remove("Mango");     // 2 children: exactly one node freed
        b.remove("Honeydew");  // leaf
        b.remove("Cherry");    // 1 child
        CHECK_EQ(FavoritesBST::liveNodeCount(), 15u);  // a:9 + b:6

        FavoritesBST c;
        c.insert(makeSong("C1", "Old Contents"));
        c = a;  // frees c's old node, copies a's 9
        CHECK_EQ(FavoritesBST::liveNodeCount(), 24u);  // a:9 + b:6 + c:9

        FavoritesBST d(std::move(c));  // a move allocates nothing
        CHECK_EQ(FavoritesBST::liveNodeCount(), 24u);
        d = std::move(b);  // frees d's 9, takes b's 6
        CHECK_EQ(FavoritesBST::liveNodeCount(), 15u);  // a:9 + d:6

        a.clear();
        CHECK_EQ(FavoritesBST::liveNodeCount(), 6u);
    }  // destructors run here
    CHECK_EQ(FavoritesBST::liveNodeCount(), 0u);
}

// ============================================================================
// 3f. TESTS: Recommender (autoplay)
// ============================================================================

// The played set on its own: mark, check, repeat marks, empty IDs, reset.
static void test_rec_played_set() {
    Recommender rec;
    CHECK_EQ(rec.playedCount(), 0u);
    CHECK(!rec.isPlayed("S001"));
    rec.markPlayed("S001");
    rec.markPlayed("S001");  // idempotent
    rec.markPlayed("S002");
    rec.markPlayed("");      // ignored
    CHECK(rec.isPlayed("S001") && rec.isPlayed("S002"));
    CHECK_EQ(rec.playedCount(), 2u);
    rec.resetPlayed();
    CHECK_EQ(rec.playedCount(), 0u);
    CHECK(!rec.isPlayed("S001"));
}

// Step 1 (greedy): seed S001 has neighbors with scores 3, 7 and 5. Picks must
// come out highest first (7, then 5, then 3), each with a reason naming the
// seed, the score and what the songs share; the seed and each pick become
// "played".
static void test_rec_greedy_pick() {
    const Catalog catalog = loadCatalogFromText(kSmallCsv);
    MockGraph graph;
    graph.addEdge("S001", "S003", 3);
    graph.addEdge("S001", "S002", 7);
    graph.addEdge("S001", "S004", 5);

    Recommender rec;
    const Recommendation r1 = rec.pickNext("S001", graph, catalog);
    CHECK(r1.found);
    CHECK_EQ(r1.songId, std::string("S002"));  // highest score
    CHECK_EQ(r1.source, PickSource::DirectNeighbor);
    CHECK_EQ(r1.hops, 1);
    CHECK(!r1.didReset);
    CHECK(has(r1.reason, "\"Alpha\""));
    CHECK(has(r1.reason, "score 7"));
    CHECK(has(r1.reason, "same artist (Artist One)"));
    CHECK(has(r1.reason, "same genre (pop)"));
    CHECK(has(r1.reason, "shared tags: upbeat, retro"));
    CHECK(rec.isPlayed("S001"));  // the seed counts as played
    CHECK(rec.isPlayed("S002"));  // so does the pick

    // Played neighbors are skipped; next best wins.
    const Recommendation r2 = rec.pickNext("S001", graph, catalog);
    CHECK_EQ(r2.songId, std::string("S004"));
    CHECK(has(r2.reason, "score 5"));
    const Recommendation r3 = rec.pickNext("S001", graph, catalog);
    CHECK_EQ(r3.songId, std::string("S003"));
    CHECK_EQ(r3.source, PickSource::DirectNeighbor);
}

// Step 1 must ignore edges that can't be valid picks (a self-loop, an ID
// that's not in the catalog, a NaN score) even when their score is the
// highest, and must break a tie in favor of the smaller ID.
static void test_rec_greedy_tie_and_bad_edges() {
    const Catalog catalog = loadCatalogFromText(kSmallCsv);
    MockGraph graph;
    graph.addDirectedEdge("S001", "S001", 100);  // self-loop: ignored
    graph.addDirectedEdge("S001", "S999", 50);   // not in catalog: ignored
    graph.addDirectedEdge("S001", "S002", std::numeric_limits<double>::quiet_NaN());  // ignored
    graph.addDirectedEdge("S001", "S005", 4);
    graph.addDirectedEdge("S001", "S003", 4);    // tie with S005 -> smaller ID wins

    Recommender rec;
    const Recommendation r1 = rec.pickNext("S001", graph, catalog);
    CHECK_EQ(r1.songId, std::string("S003"));
    CHECK_EQ(r1.source, PickSource::DirectNeighbor);
    const Recommendation r2 = rec.pickNext("S001", graph, catalog);
    CHECK_EQ(r2.songId, std::string("S005"));
    CHECK(!rec.isPlayed("S999"));
}

// Steps 2, 3 and 4 in one scenario on the graph drawn below. With all of
// S001's neighbors played, BFS must find the closest unplayed songs in order
// (2 hops, 2 hops, then 3 hops), reporting the distance and the song it went
// through. When the connected part runs out, the isolated S007 comes from the
// catalog fallback. Once all 8 have played, the next call resets and starts
// a new cycle.
static void test_rec_bfs_fallback() {
    const Catalog catalog = loadCatalogFromText(kSmallCsv);
    // S001 -- S002 (7)          S007 isolated
    //      -- S004 (5) -- S005 (2)
    //      -- S003 (3) -- S006 (4) -- S008 (1)
    MockGraph graph;
    graph.addEdge("S001", "S002", 7);
    graph.addEdge("S001", "S004", 5);
    graph.addEdge("S001", "S003", 3);
    graph.addEdge("S004", "S005", 2);
    graph.addEdge("S003", "S006", 4);
    graph.addEdge("S006", "S008", 1);

    Recommender rec;
    rec.markPlayed("S002");
    rec.markPlayed("S003");
    rec.markPlayed("S004");  // all of S001's neighbors have played

    // BFS explores S001's neighbors strongest-first (S002, S004, S003), so it
    // reaches S005 through Delta before S006 through Charlie.
    const Recommendation r1 = rec.pickNext("S001", graph, catalog);
    CHECK(r1.found);
    CHECK_EQ(r1.songId, std::string("S005"));
    CHECK_EQ(r1.source, PickSource::GraphSearch);
    CHECK_EQ(r1.hops, 2);
    CHECK(has(r1.reason, "2 hops"));
    CHECK(has(r1.reason, "via \"Delta\""));

    const Recommendation r2 = rec.pickNext("S001", graph, catalog);
    CHECK_EQ(r2.songId, std::string("S006"));
    CHECK_EQ(r2.hops, 2);
    CHECK(has(r2.reason, "via \"Charlie\""));

    const Recommendation r3 = rec.pickNext("S001", graph, catalog);
    CHECK_EQ(r3.songId, std::string("S008"));
    CHECK_EQ(r3.source, PickSource::GraphSearch);
    CHECK_EQ(r3.hops, 3);

    // The component is used up, but S007 (isolated) hasn't played: catalog fallback.
    const Recommendation r4 = rec.pickNext("S001", graph, catalog);
    CHECK_EQ(r4.songId, std::string("S007"));
    CHECK_EQ(r4.source, PickSource::CatalogFallback);
    CHECK(!r4.didReset);  // no reset while an unplayed song exists
    CHECK(has(r4.reason, "No unplayed songs are connected"));

    // Now all 8 have played: reset, keep the seed marked, greedy pick again.
    const Recommendation r5 = rec.pickNext("S001", graph, catalog);
    CHECK(r5.didReset);
    CHECK_EQ(r5.songId, std::string("S002"));
    CHECK_EQ(r5.source, PickSource::DirectNeighbor);
    CHECK(has(r5.reason, "new cycle"));
    CHECK(rec.isPlayed("S001"));
    CHECK(rec.isPlayed("S002"));
    CHECK_EQ(rec.playedCount(), 2u);
}

// Step 3 situations: a seed with no edges, a seed ID that doesn't exist, and
// no seed at all ("" means nothing has played yet). Each falls back to the
// first unplayed song in catalog order, with a reason that fits.
static void test_rec_isolated_unknown_and_empty_seed() {
    const Catalog catalog = loadCatalogFromText(kSmallCsv);
    MockGraph graph;
    graph.addEdge("S001", "S002", 1);

    {
        // Isolated node (degree 0): fall back to the catalog.
        Recommender rec;
        const Recommendation r = rec.pickNext("S007", graph, catalog);
        CHECK(r.found);
        CHECK_EQ(r.source, PickSource::CatalogFallback);
        CHECK_EQ(r.songId, std::string("S001"));
        CHECK_EQ(r.hops, 0);
        CHECK(has(r.reason, "\"Golf\""));
        CHECK(rec.isPlayed("S007"));
    }
    {
        // Unknown seed: not marked, catalog fallback.
        Recommender rec;
        const Recommendation r = rec.pickNext("S999", graph, catalog);
        CHECK(r.found);
        CHECK_EQ(r.songId, std::string("S001"));
        CHECK_EQ(r.source, PickSource::CatalogFallback);
        CHECK(has(r.reason, "not in the catalog"));
        CHECK(!rec.isPlayed("S999"));
    }
    {
        // No history yet (empty seed): first unplayed song.
        Recommender rec;
        rec.markPlayed("S001");
        const Recommendation r = rec.pickNext("", graph, catalog);
        CHECK_EQ(r.songId, std::string("S002"));
        CHECK_EQ(r.source, PickSource::CatalogFallback);
        CHECK(has(r.reason, "No previous song"));
    }
}

// The smallest catalogs: an empty catalog returns found == false; a
// single-song catalog keeps replaying its only song, and repeated calls
// always return (no infinite loop).
static void test_rec_empty_and_single_song_catalog() {
    MockGraph graph;
    {
        const Catalog empty;
        Recommender rec;
        const Recommendation r = rec.pickNext("S001", graph, empty);
        CHECK(!r.found);
        CHECK(r.songId.empty());
        CHECK_EQ(r.source, PickSource::None);
        CHECK(has(r.reason, "empty"));
        CHECK_EQ(rec.playedCount(), 0u);
    }
    {
        const Catalog single = loadCatalogFromText(
            "id,title,artist,album,genre,tags,year,bpm\n"
            "S001,Solo,Artist,Album,pop,a;b;c,2000,100\n");
        Recommender rec;
        // Nothing played yet: the only song is the first pick.
        const Recommendation first = rec.pickNext("", graph, single);
        CHECK(first.found && first.songId == "S001");
        CHECK_EQ(first.source, PickSource::CatalogFallback);
        // From then on it can only replay. Each call ends; no infinite loop.
        for (int i = 0; i < 5; ++i) {
            const Recommendation r = rec.pickNext("S001", graph, single);
            CHECK(r.found);
            CHECK_EQ(r.songId, std::string("S001"));
            CHECK_EQ(r.source, PickSource::Replay);
            CHECK(r.didReset);
        }
    }
}

// Simulates 40 autoplay picks in a row, each seeded by the previous pick,
// on a graph with two separate pieces plus an isolated song. Checks that no
// song repeats within a cycle, a reset happens only once the whole catalog
// has played, and the song that just played never comes straight back.
// The loop has a fixed length, so even a buggy Recommender can't hang the
// test run.
static void test_rec_full_cycles_no_repeats() {
    const Catalog catalog = loadCatalogFromText(kSmallCsv);
    MockGraph graph;  // two components plus an isolated node
    graph.addEdge("S001", "S002", 7);
    graph.addEdge("S002", "S003", 2);
    graph.addEdge("S003", "S004", 5);
    graph.addEdge("S005", "S006", 4);
    graph.addEdge("S006", "S008", 3);

    Recommender rec;
    std::set<std::string> cycle;
    std::string seed;
    int resets = 0;
    for (int i = 0; i < 40; ++i) {  // bounded, so a bug can't loop forever
        const Recommendation r = rec.pickNext(seed, graph, catalog);
        CHECK(r.found);
        if (r.didReset) {
            ++resets;
            CHECK_EQ(cycle.size(), catalog.size());  // only reset after everything played
            cycle.clear();
            cycle.insert(seed);  // the seed stays played in the new cycle
        }
        CHECK(cycle.insert(r.songId).second);  // no repeats within a cycle
        CHECK(r.songId != seed);               // never the same song twice in a row
        seed = r.songId;
    }
    CHECK(resets >= 4);
}

// End to end, like a long listening session on the real 50 songs (with the
// tag-based mock graph): starting from Blinding Lights, 49 picks in a row
// must cover every other song with no repeats and no reset; the 50th pick
// starts a new cycle. Also prints how many picks each step produced.
static void test_rec_autoplay_real_catalog() {
    const Catalog catalog = loadRealCatalog();
    const MockGraph graph = buildTagGraph(catalog);
    Recommender rec;

    // Blinding Lights -> Save Your Tears: same artist + genre + 2 tags = 7.
    const Recommendation first = rec.pickNext("S001", graph, catalog);
    CHECK_EQ(first.songId, std::string("S002"));
    CHECK_EQ(first.source, PickSource::DirectNeighbor);
    CHECK(has(first.reason, "same artist (The Weeknd)"));

    std::set<std::string> played{"S001", first.songId};
    std::map<PickSource, int> sources{{first.source, 1}};
    std::string seed = first.songId;
    for (int i = 0; i < 48; ++i) {  // 48 more picks cover the other songs
        const Recommendation r = rec.pickNext(seed, graph, catalog);
        CHECK(r.found);
        CHECK(!r.didReset);
        CHECK(played.insert(r.songId).second);
        ++sources[r.source];
        seed = r.songId;
    }
    CHECK_EQ(played.size(), 50u);

    // 50th pick: every song has played, so a new cycle starts.
    const Recommendation wrap = rec.pickNext(seed, graph, catalog);
    CHECK(wrap.found && wrap.didReset);
    CHECK(wrap.songId != seed);

    std::cout << "        autoplay path over 49 picks: " << sources[PickSource::DirectNeighbor]
              << " neighbor, " << sources[PickSource::GraphSearch] << " BFS, "
              << sources[PickSource::CatalogFallback] << " catalog fallback\n";
}

// ============================================================================
// 3g. TESTS: GraphAdapter (THE SIMILARITYGRAPH CONTRACT in Recommender.h)
//
// Roberto's SimilarityGraph is plugged into the Recommender with
// GraphAdapter<SimilarityGraph>. The fake graphs below are written exactly
// the way the contract describes, so if they work, a SimilarityGraph that
// follows the contract works too.
// They live in namespace `fake` so they can never collide with the real
// SimilarityGraph / Edge names.
// ============================================================================
namespace fake {

// Exactly the shape the contract asks for.
struct Edge {
    std::string to;
    double weight;
};

class SimilarityGraph {
public:
    // Extra members are allowed by the contract; GraphAdapter ignores them.
    void connect(const std::string& a, const std::string& b, double weight) {
        adjacency_[a].push_back({b, weight});
        adjacency_[b].push_back({a, weight});
    }

    // The one method the contract requires: const, edges returned by value,
    // and an unknown ID gives an empty list (find(), not at()).
    std::vector<Edge> getNeighbors(const std::string& songId) const {
        const auto it = adjacency_.find(songId);
        return it == adjacency_.end() ? std::vector<Edge>{} : it->second;
    }

private:
    std::unordered_map<std::string, std::vector<Edge>> adjacency_;
};

// Variations the contract also allows: an int weight, extra fields in the
// edge, and getNeighbors() returning a const reference instead of a copy.
struct IntEdge {
    std::string to;
    int weight;
    std::string label;  // extra field: GraphAdapter ignores it
};

class RefGraph {
public:
    void addDirected(const std::string& from, const std::string& to, int weight) {
        adjacency_[from].push_back({to, weight, "extra"});
    }

    const std::vector<IntEdge>& getNeighbors(const std::string& songId) const {
        static const std::vector<IntEdge> kNoEdges;  // returned for unknown IDs
        const auto it = adjacency_.find(songId);
        return it == adjacency_.end() ? kNoEdges : it->second;
    }

private:
    std::unordered_map<std::string, std::vector<IntEdge>> adjacency_;
};

} // namespace fake

// Compile-time checks of the contract helpers: graphs and edges shaped like
// the contract are accepted, and wrong names are recognized as such (which is
// what makes GraphAdapter stop with its readable static_assert message).
static_assert(graph_contract::HasGetNeighbors<fake::SimilarityGraph>::value,
              "a contract-shaped graph must be accepted");
static_assert(graph_contract::HasGetNeighbors<fake::RefGraph>::value,
              "getNeighbors() returning a const reference must be accepted");
static_assert(!graph_contract::HasGetNeighbors<MockGraph>::value,
              "MockGraph has neighborsOf(), not getNeighbors()");
static_assert(graph_contract::IsEdgeLike<fake::Edge>::value, "the contract's Edge");
static_assert(graph_contract::IsEdgeLike<fake::IntEdge>::value, "an int weight is allowed");
static_assert(!graph_contract::IsEdgeLike<WeightedEdge>::value,
              "WeightedEdge has `score`, not `weight`");
static_assert(std::is_base_of<GraphView, GraphAdapter<fake::SimilarityGraph>>::value,
              "a GraphAdapter must be usable wherever a GraphView is expected");

// Edges as sorted (neighbor ID, score) pairs, so two edge lists can be
// compared with == whatever order they came in.
static std::vector<std::pair<std::string, double>> edgePairs(const std::vector<WeightedEdge>& edges) {
    std::vector<std::pair<std::string, double>> out;
    for (const WeightedEdge& e : edges) out.push_back({e.to, e.score});
    std::sort(out.begin(), out.end());
    return out;
}

// Copies every edge of a MockGraph into a fake::SimilarityGraph, so the two
// describe exactly the same graph. (MockGraph::addEdge stores each edge in
// both directions; `id < to` copies each one once.)
static fake::SimilarityGraph copyToContractGraph(const MockGraph& mock, const Catalog& catalog) {
    fake::SimilarityGraph graph;
    for (const Song& song : catalog.songs()) {
        for (const WeightedEdge& e : mock.neighborsOf(song.id)) {
            if (song.id < e.to) graph.connect(song.id, e.to, e.score);
        }
    }
    return graph;
}

// GraphAdapter on a graph written exactly like the contract:
//   - neighborsOf() returns the graph's edges, converted to WeightedEdge
//   - an isolated, unknown or empty ID gives an empty list
//   - autoplay through the adapter makes exactly the same picks, with the
//     same reasons, as through the MockGraph the other tests use
//   - the adapter reads the live graph: an edge added later shows up
static void test_adapter_contract_graph() {
    const Catalog catalog = loadCatalogFromText(kSmallCsv);
    MockGraph mock;  // the same graph as in test_rec_bfs_fallback
    mock.addEdge("S001", "S002", 7);
    mock.addEdge("S001", "S004", 5);
    mock.addEdge("S001", "S003", 3);
    mock.addEdge("S004", "S005", 2);
    mock.addEdge("S003", "S006", 4);
    mock.addEdge("S006", "S008", 1);
    fake::SimilarityGraph graph = copyToContractGraph(mock, catalog);

    const GraphAdapter<fake::SimilarityGraph> view(graph);
    CHECK_EQ(view.neighborsOf("S001").size(), 3u);
    for (const Song& song : catalog.songs()) {
        CHECK(edgePairs(view.neighborsOf(song.id)) == edgePairs(mock.neighborsOf(song.id)));
    }
    CHECK(view.neighborsOf("S007").empty());  // isolated song
    CHECK(view.neighborsOf("S999").empty());  // unknown ID
    CHECK(view.neighborsOf("").empty());      // no ID

    // 20 picks in a row (more than two full cycles of 8 songs, so resets are
    // included): both routes must agree on every field.
    Recommender viaAdapter;
    Recommender viaMock;
    std::string seedA;
    std::string seedM;
    for (int i = 0; i < 20; ++i) {
        const Recommendation a = viaAdapter.pickNext(seedA, view, catalog);
        const Recommendation m = viaMock.pickNext(seedM, mock, catalog);
        CHECK_EQ(a.songId, m.songId);
        CHECK_EQ(a.source, m.source);
        CHECK_EQ(a.hops, m.hops);
        CHECK_EQ(a.didReset, m.didReset);
        CHECK_EQ(a.reason, m.reason);
        seedA = a.songId;
        seedM = m.songId;
    }

    // The adapter holds a reference, not a copy: a song connected after the
    // adapter was created is seen straight away.
    graph.connect("S007", "S008", 9);
    const std::vector<WeightedEdge> late = view.neighborsOf("S007");
    CHECK_EQ(late.size(), 1u);
    if (late.size() == 1) {
        CHECK_EQ(late[0].to, std::string("S008"));
        CHECK_EQ(late[0].score, 9.0);
    }
}

// The contract also allows an int weight, extra fields on the edge, and
// getNeighbors() returning a const reference. The adapter passes every edge
// through unchanged; it's the Recommender that ignores bad ones (self-loop,
// unknown ID) and follows one-way edges as given.
static void test_adapter_variants() {
    const Catalog catalog = loadCatalogFromText(kSmallCsv);
    fake::RefGraph graph;
    graph.addDirected("S001", "S001", 100);  // self-loop
    graph.addDirected("S001", "S999", 50);   // not in the catalog
    graph.addDirected("S001", "S003", 4);
    graph.addDirected("S001", "S005", 6);
    graph.addDirected("S005", "S008", 1);    // one-way: S005 -> S008 only

    const GraphAdapter<fake::RefGraph> view(graph);
    const GraphView& asView = view;  // used through the base class, like pickNext() does
    const std::vector<std::pair<std::string, double>> expected = {
        {"S001", 100.0}, {"S003", 4.0}, {"S005", 6.0}, {"S999", 50.0}};
    CHECK(edgePairs(asView.neighborsOf("S001")) == expected);
    CHECK(asView.neighborsOf("S008").empty());  // the one-way edge doesn't come back
    CHECK(asView.neighborsOf("S404").empty());  // unknown ID

    Recommender rec;
    const Recommendation r1 = rec.pickNext("S001", view, catalog);
    CHECK_EQ(r1.songId, std::string("S005"));  // best valid neighbor (6)
    CHECK_EQ(r1.source, PickSource::DirectNeighbor);
    CHECK(has(r1.reason, "score 6"));            // an int weight prints without decimals
    const Recommendation r2 = rec.pickNext("S001", view, catalog);
    CHECK_EQ(r2.songId, std::string("S003"));

    // S001's usable neighbors have all played: BFS walks the one-way edge
    // S005 -> S008.
    const Recommendation r3 = rec.pickNext("S001", view, catalog);
    CHECK_EQ(r3.songId, std::string("S008"));
    CHECK_EQ(r3.source, PickSource::GraphSearch);
    CHECK_EQ(r3.hops, 2);
    CHECK(has(r3.reason, "via \"Echo\""));
    CHECK(!rec.isPlayed("S999"));
}

// ============================================================================
// 4. main(): run every test, print a summary, exit 0 (all passed) or 1
//
// Optional argument: the path to a different songs.csv. Without one, the
// tests use data/songs.csv, or ../data/songs.csv if the program was started
// from inside the tests/ folder (as VS Code's Run button does).
// ============================================================================

int main(int argc, char* argv[]) {
    if (argc > 1) {
        g_dataPath = argv[1];
    } else if (!std::ifstream(g_dataPath)) {
        g_dataPath = "../data/songs.csv";  // allow running from tests/
    }

    std::cout << "Spotilite: Nicolas's unit tests (data: " << g_dataPath << ")\n";

    std::cout << "\n[text helpers]\n";
    RUN(test_text_helpers);

    std::cout << "\n[catalog loading]\n";
    RUN(test_load_real_csv);
    RUN(test_load_missing_file);
    RUN(test_load_malformed_rows);
    RUN(test_load_header_edge_cases);

    std::cout << "\n[catalog browse & add]\n";
    RUN(test_browse_orders);
    RUN(test_add_song);

    std::cout << "\n[favorites BST]\n";
    RUN(test_bst_empty);
    RUN(test_bst_insert_search_inorder);
    RUN(test_bst_remove_cases);
    RUN(test_bst_copy_and_move);
    RUN(test_bst_bulk_with_catalog);
    RUN(test_bst_no_leaks);

    std::cout << "\n[recommender]\n";
    RUN(test_rec_played_set);
    RUN(test_rec_greedy_pick);
    RUN(test_rec_greedy_tie_and_bad_edges);
    RUN(test_rec_bfs_fallback);
    RUN(test_rec_isolated_unknown_and_empty_seed);
    RUN(test_rec_empty_and_single_song_catalog);
    RUN(test_rec_full_cycles_no_repeats);
    RUN(test_rec_autoplay_real_catalog);

    std::cout << "\n[graph adapter: the SimilarityGraph contract]\n";
    RUN(test_adapter_contract_graph);
    RUN(test_adapter_variants);

    std::cout << "\n" << (g_checks - g_failures) << "/" << g_checks << " checks passed";
    if (g_failures == 0) {
        std::cout << ". ALL TESTS PASSED\n";
        return 0;
    }
    std::cout << ". " << g_failures << " FAILED\n";
    return 1;
}
