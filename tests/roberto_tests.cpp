// ============================================================================
// tests/roberto_tests.cpp: unit tests for SimilarityGraph and Player
// Owner: Roberto
//
// Run with:  make test_roberto     (Windows: mingw32-make test_roberto)
// Or:        ./roberto_tests [path/to/songs.csv]   (default data/songs.csv)
// Exits with 0 if every check passes, 1 otherwise.
// ============================================================================

#include "../Loader.h"
#include "../Player.h"
#include "../Recommender.h"
#include "../SimilarityGraph.h"

#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failed = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failed;                                                          \
            std::cout << "  FAIL " << __FILE__ << ':' << __LINE__ << "  " #cond "\n"; \
        }                                                                        \
    } while (0)

Song makeSong(const std::string& id, const std::string& artist, const std::string& genre,
              const std::vector<std::string>& tags) {
    Song s;
    s.id = id;
    s.title = "Title " + id;
    s.artist = artist;
    s.genre = genre;
    s.tags = tags;
    s.year = 2000;
    s.bpm = 100;
    return s;
}

double weightBetween(const SimilarityGraph& g, const std::string& a, const std::string& b) {
    for (const Edge& e : g.getNeighbors(a)) {
        if (e.to == b) return e.weight;
    }
    return 0;
}

Catalog smallCatalog() {
    std::istringstream csv(
        "id,title,artist,album,genre,tags,year,bpm\n"
        "S001,Alpha,Artist One,A,pop,retro;synth,2000,100\n"
        "S002,Bravo,Artist One,A,pop,retro,2001,110\n"
        "S003,Charlie,Artist Two,B,rock,guitar,2002,120\n"
        "S004,Delta,Artist Three,C,jazz,smooth,2003,90\n");
    Catalog c;
    c.loadFromStream(csv);
    return c;
}

void testScore() {
    std::cout << "SimilarityGraph::score\n";
    const Song a = makeSong("S1", "The Weeknd", "pop", {"retro", "synth", "night"});
    const Song b = makeSong("S2", "the weeknd", "pop", {"synth", "retro"});
    const Song c = makeSong("S3", "Someone", "rock", {"guitar"});
    const Song d = makeSong("S4", "Someone Else", "pop", {"night"});
    CHECK(SimilarityGraph::score(a, b) == 3 + 2 + 2);  // artist (any case) + genre + 2 tags
    CHECK(SimilarityGraph::score(b, a) == SimilarityGraph::score(a, b));  // symmetric
    CHECK(SimilarityGraph::score(a, c) == 0);
    CHECK(SimilarityGraph::score(a, d) == 2 + 1);
    CHECK(SimilarityGraph::score(Song{}, Song{}) == 0);  // blank songs don't match on ""
}

void testGraphBasics() {
    std::cout << "SimilarityGraph basics\n";
    SimilarityGraph g;
    CHECK(g.nodeCount() == 0);
    CHECK(g.getNeighbors("S999").empty());  // unknown ID: empty, no throw
    CHECK(g.getNeighbors("").empty());

    CHECK(g.addSong(makeSong("S1", "X", "pop", {"a", "b"})));
    CHECK(g.addSong(makeSong("S2", "X", "pop", {"a"})));
    CHECK(g.addSong(makeSong("S3", "Y", "rock", {"z"})));  // nothing in common
    CHECK(!g.addSong(makeSong("S1", "X", "pop", {})));    // duplicate ID refused
    CHECK(!g.addSong(Song{}));                             // blank ID refused

    CHECK(g.nodeCount() == 3);
    CHECK(g.edgeCount() == 1);
    CHECK(weightBetween(g, "S1", "S2") == 6);
    CHECK(weightBetween(g, "S2", "S1") == 6);  // stored both ways
    CHECK(g.contains("S3"));
    CHECK(g.getNeighbors("S3").empty());       // isolated, but still a node

    g.clear();
    CHECK(g.nodeCount() == 0 && g.edgeCount() == 0);
}

void testGraphFromRealCatalog(const Catalog& catalog) {
    std::cout << "SimilarityGraph from the real catalog\n";
    SimilarityGraph g;
    g.buildFromCatalog(catalog);
    CHECK(g.nodeCount() == catalog.size());

    // README example: Blinding Lights -> Save Your Tears = 7.
    CHECK(weightBetween(g, "S001", "S002") == 7);

    // Every edge is symmetric, positive, not a self-loop, and points at a real song.
    std::size_t directed = 0;
    bool allGood = true;
    for (const Song& s : catalog.songs()) {
        for (const Edge& e : g.getNeighbors(s.id)) {
            ++directed;
            if (e.to == s.id || e.weight <= 0 || !catalog.containsId(e.to) ||
                weightBetween(g, e.to, s.id) != e.weight) {
                allGood = false;
            }
        }
    }
    CHECK(allGood);
    CHECK(directed == 2 * g.edgeCount());

    // Building twice doesn't duplicate anything.
    const std::size_t edges = g.edgeCount();
    g.buildFromCatalog(catalog);
    CHECK(g.edgeCount() == edges);

    // Works through GraphAdapter (the contract in Recommender.h).
    const GraphAdapter<SimilarityGraph> view(g);
    CHECK(view.neighborsOf("S001").size() == g.getNeighbors("S001").size());
    CHECK(view.neighborsOf("nope").empty());
}

void testPlayerPlayAndPrevious() {
    std::cout << "Player play / previous\n";
    Catalog catalog = smallCatalog();
    SimilarityGraph graph;
    graph.buildFromCatalog(catalog);
    Recommender rec;
    Player p(catalog, graph, rec);

    CHECK(p.current() == nullptr);
    CHECK(!p.previous().ok);  // nothing played

    CHECK(!p.play("S999").ok);  // unknown ID
    CHECK(p.historySize() == 0);

    PlayResult r = p.play("S001");
    CHECK(r.ok && r.song && r.song->id == "S001" && r.source == PlaySource::User);
    CHECK(rec.isPlayed("S001"));
    CHECK(!p.previous().ok);  // only one song so far

    p.play("S003");
    CHECK(p.current()->id == "S003");
    r = p.previous();
    CHECK(r.ok && r.song->id == "S001" && r.source == PlaySource::Previous);
    CHECK(p.current()->id == "S001");
    CHECK(p.historySize() == 1);
}

void testPlayerQueue() {
    std::cout << "Player queue\n";
    Catalog catalog = smallCatalog();
    SimilarityGraph graph;
    graph.buildFromCatalog(catalog);
    Recommender rec;
    Player p(catalog, graph, rec);

    CHECK(!p.enqueue("S999"));
    CHECK(p.enqueue("S004"));
    CHECK(p.enqueue("S003"));
    CHECK(p.queueSize() == 2 && p.peekQueue() == "S004");

    PlayResult r = p.playNext();  // first in, first out
    CHECK(r.ok && r.song->id == "S004" && r.source == PlaySource::Queue);
    r = p.playNext();
    CHECK(r.ok && r.song->id == "S003" && r.source == PlaySource::Queue);
    CHECK(p.queueSize() == 0 && p.peekQueue().empty());
    CHECK(rec.isPlayed("S003") && rec.isPlayed("S004"));
}

void testPlayerAutoplay() {
    std::cout << "Player autoplay\n";
    Catalog catalog = smallCatalog();
    SimilarityGraph graph;
    graph.buildFromCatalog(catalog);
    Recommender rec;
    Player p(catalog, graph, rec);

    p.play("S001");
    PlayResult r = p.playNext();  // queue empty -> autoplay picks the best neighbor
    CHECK(r.ok && r.source == PlaySource::Autoplay && r.song->id == "S002");
    CHECK(r.message.find("Alpha") != std::string::npos);  // reason names the seed

    // Empty catalog: autoplay fails cleanly.
    Catalog empty;
    SimilarityGraph emptyGraph;
    Recommender rec2;
    Player p2(empty, emptyGraph, rec2);
    r = p2.playNext();
    CHECK(!r.ok && !r.message.empty());
}

void testFullAutoplayCycle(const Catalog& catalog) {
    std::cout << "Autoplay through the whole real catalog\n";
    SimilarityGraph graph;
    graph.buildFromCatalog(catalog);
    Recommender rec;
    Player p(catalog, graph, rec);

    p.play("S001");
    std::set<std::string> seen{"S001"};
    bool allAutoplay = true;
    for (std::size_t i = 1; i < catalog.size(); ++i) {
        const PlayResult r = p.playNext();
        if (!r.ok || r.source != PlaySource::Autoplay) allAutoplay = false;
        if (r.ok) seen.insert(r.song->id);
    }
    CHECK(allAutoplay);
    CHECK(seen.size() == catalog.size());  // every song once, no repeats

    // The next pick starts a new round and is not the song that just played.
    const std::string last = p.current()->id;
    const PlayResult r = p.playNext();
    CHECK(r.ok && r.song->id != last);
}

void testNewSongGetsEdges(Catalog catalog) {
    std::cout << "Adding a song connects it in the graph\n";
    SimilarityGraph graph;
    graph.buildFromCatalog(catalog);
    const std::size_t nodes = graph.nodeCount();
    const AddSongResult added = catalog.addSong("Test Song", "The Weeknd", "", "pop",
                                                {"retro", "synth"}, 2024, 120);
    CHECK(added.ok);
    CHECK(graph.addSong(added.song));
    CHECK(graph.nodeCount() == nodes + 1);
    CHECK(weightBetween(graph, added.song.id, "S001") == 7);
    CHECK(weightBetween(graph, "S001", added.song.id) == 7);
}

}  // namespace

int main(int argc, char* argv[]) {
    const std::string path = argc > 1 ? argv[1] : "data/songs.csv";
    Catalog real;
    const LoadResult load = real.loadFromFile(path);
    if (!load.ok) {
        std::cout << "cannot open file " << path << " (run from the project root)\n";
        return 1;
    }

    testScore();
    testGraphBasics();
    testGraphFromRealCatalog(real);
    testPlayerPlayAndPrevious();
    testPlayerQueue();
    testPlayerAutoplay();
    testFullAutoplayCycle(real);
    testNewSongGetsEdges(real);

    std::cout << '\n' << (g_checks - g_failed) << '/' << g_checks << " checks passed. "
              << (g_failed == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED") << '\n';
    return g_failed == 0 ? 0 : 1;
}
