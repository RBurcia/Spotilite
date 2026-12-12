// ============================================================================
// Recommender.h: the autoplay engine ("what should play next?")
// Owner: Nicolas
// ============================================================================
//
// WHAT THIS FILE IS
//   When the play queue runs out, Spotilite keeps the music going on its own
//   (autoplay). The Recommender decides which song comes next, using two rules:
//     1. The next song should sound like the one that just played.
//     2. No song repeats until EVERY song in the catalog has played once.
//
// WHERE "SOUNDS LIKE" COMES FROM: THE SIMILARITY GRAPH
//   Roberto's SimilarityGraph links songs that have things in common (same
//   artist, same genre, shared tags). Each link (edge) has a score: the higher
//   the score, the more similar the two songs. Picture it like this:
//
//     Save Your Tears ---7--- Blinding Lights ---5--- As It Was
//                                   |
//                                   3
//                                   |
//                             Midnight City ---2--- Teardrop
//
//   The song that just played is called the SEED (it's the top of the
//   player's history stack). Songs joined to it by one edge are its NEIGHBORS.
//
// HOW A SONG IS PICKED (pickNext), in order until one step succeeds:
//   1. GREEDY:   among the seed's neighbors that haven't played, take the one
//                with the highest score. In the picture, after Blinding Lights:
//                Save Your Tears (7).
//   2. BFS:      if every neighbor has already played, search outward through
//                the graph one "ring" at a time (breadth-first search) and take
//                the closest unplayed song, i.e. the one with the fewest links
//                from the seed. In the picture, if all three neighbors have
//                played, Teardrop (2 links away, via Midnight City) is next.
//   3. CATALOG:  if no unplayed song is connected to the seed at all (the seed
//                has no edges, the graph is in separate pieces, or the seed ID
//                is unknown/empty), take the next unplayed song in catalog order.
//   4. RESET:    if every song in the catalog has played, start a new round:
//                forget the played list (the seed stays marked so it doesn't
//                play twice in a row), then go back to step 1.
//   Every pick comes with a plain-English `reason` that the player can show:
//     Similar to "Blinding Lights" (score 7): same artist (The Weeknd), ...
//
// HOW IT CONNECTS TO ROBERTO'S SimilarityGraph
//   This file does NOT include SimilarityGraph.h. The Recommender reads the
//   graph only through GraphView, a one-method interface ("who are this
//   song's neighbors, and how similar is each?").
//   GraphAdapter<SimilarityGraph> answers that question for any graph that
//   follows THE SIMILARITYGRAPH CONTRACT written out below, so wiring the
//   real graph in is one line in Player.cpp / main.cpp:
//
//       GraphAdapter<SimilarityGraph> graphView(graph);
//       Recommendation next = recommender.pickNext(seedId, graphView, catalog);
//
//   Because of this, the module compiles and is fully tested on its own: the
//   unit tests plug in fake graphs the same way.
//
// WHO MARKS SONGS AS PLAYED
//   pickNext() marks the seed and the song it picks as played automatically.
//   The Player should ALSO call markPlayed(id) whenever the user plays a song
//   by hand, so autoplay doesn't pick it again this round.
//
// AT A GLANCE
//   Recommender r;
//   r.markPlayed("S001");                            // user played a song
//   Recommendation next = r.pickNext(history.top(), graphView, catalog);
//   if (next.found) { /* play next.songId */ std::cout << next.reason; }
//
// COST (V = songs in the graph, E = edges, d = neighbors of one song,
//       n = songs in the catalog)
//   markPlayed / isPlayed   O(1) average (hash set)
//   pickNext                O(n + V + E log d) time, O(V) extra space. The BFS
//                           sorts each neighbor list by score; the catalog is
//                           scanned for the reset check and the fallback.
//                           It always finishes: no loop can run forever.
// ============================================================================

#ifndef SPOTILITE_RECOMMENDER_H
#define SPOTILITE_RECOMMENDER_H

#include "Loader.h"  // Catalog (to look up songs and list every song)

#include <cstddef>        // std::size_t
#include <iterator>       // std::begin (used by GraphAdapter's checks)
#include <string>
#include <type_traits>    // std::void_t, std::true_type (GraphAdapter's checks)
#include <unordered_set>  // the set of played song IDs
#include <utility>        // std::declval (GraphAdapter's checks)
#include <vector>

// ============================================================================
// THE SIMILARITYGRAPH CONTRACT
// What Roberto's SimilarityGraph.h needs so that GraphAdapter (below) can
// plug it into the Recommender with no other code:
//
//   struct Edge {
//       std::string to;   // ID of the neighbor song, e.g. "S002"
//       double weight;    // similarity score: higher = more similar
//   };                    // (int weight also works; it's converted to double)
//
//   class SimilarityGraph {
//   public:
//       // Every edge leaving songId. Must be a CONST member function.
//       // Returning const std::vector<Edge>& (no copy) is also fine.
//       std::vector<Edge> getNeighbors(const std::string& songId) const;
//   };
//
// Rules getNeighbors() must follow:
//   - an unknown ID or a song with no edges returns an EMPTY list. It must not
//     throw (use find(), not at(), on an unordered_map).
//   - edge order doesn't matter: the Recommender sorts by score itself
//
// Things the Recommender handles for you (no need to filter them out):
//   - one-way edges: the Recommender simply follows whatever getNeighbors()
//     returns
//   - self-loops (a song linked to itself) and duplicate edges
//   - edges to IDs that aren't in the Catalog (skipped)
//   - NaN weights (skipped)
//
// Only `to`, `weight` and getNeighbors() are used. The graph may have any
// other members (addSong, buildFromCatalog, ...). Edge and SimilarityGraph
// may also be named differently: GraphAdapter works with any class name, as
// long as the method is called getNeighbors and the fields `to` and `weight`.
// If those names differ, either rename them or write a 10-line GraphView
// subclass by hand (example in README.md).
// ============================================================================

// One edge as the Recommender sees it: "neighbor `to` is this similar to me".
// (Named WeightedEdge, not Edge, so it can't clash with Roberto's Edge.)
struct WeightedEdge {
    std::string to;      // neighbor song ID, e.g. "S002"
    double score = 0.0;  // similarity; higher = more similar
};

// The read-only view of the similarity graph that the Recommender uses:
// everything it needs from the graph, and nothing more.
//
// This is an ABSTRACT CLASS (an interface): `= 0` means "no code here; every
// class that inherits from GraphView must write its own neighborsOf()". The
// Recommender can then work with ANY graph that does so: Roberto's real one
// (through GraphAdapter), or the fake graphs in the unit tests.
class GraphView {
public:
    // Virtual destructor: required in any base class used through a
    // pointer/reference, so the derived class's destructor also runs.
    virtual ~GraphView() = default;

    // Returns every song directly connected to songId, with its score.
    //   songId   the song whose neighbors are wanted, e.g. "S001"
    // Returns: the edges in any order; empty for an unknown or isolated ID.
    virtual std::vector<WeightedEdge> neighborsOf(const std::string& songId) const = 0;
};

// ----------------------------------------------------------------------------
// Compile-time checks used by GraphAdapter. You don't need to read these: they
// replace a page of template errors with one sentence that names the problem,
// if a graph doesn't follow the contract.
// (std::void_t<X> is valid only if the expression X compiles; the partial
// specialization is then chosen, giving true_type; otherwise false_type.)
// ----------------------------------------------------------------------------
namespace graph_contract {

// Does `const G` have getNeighbors(const std::string&)?
template <typename G, typename = void>
struct HasGetNeighbors : std::false_type {};
template <typename G>
struct HasGetNeighbors<G, std::void_t<decltype(std::declval<const G&>().getNeighbors(
                              std::declval<const std::string&>()))>> : std::true_type {};

// Does an edge of type E have `.to` (a string) and a numeric `.weight`?
template <typename E, typename = void>
struct IsEdgeLike : std::false_type {};
template <typename E>
struct IsEdgeLike<E, std::void_t<decltype(std::string(std::declval<const E&>().to)),
                                 decltype(static_cast<double>(std::declval<const E&>().weight))>>
    : std::true_type {};

} // namespace graph_contract

// ----------------------------------------------------------------------------
// GraphAdapter<Graph>: plugs any graph that follows THE SIMILARITYGRAPH
// CONTRACT into the Recommender. It's a thin wrapper: it keeps a reference to
// the graph and, when asked for a song's neighbors, calls
// graph.getNeighbors(id) and converts each {to, weight} into a WeightedEdge.
//
//   SimilarityGraph graph;                          // Roberto's graph
//   GraphAdapter<SimilarityGraph> graphView(graph); // costs nothing to create
//   recommender.pickNext(seedId, graphView, catalog);
//
// - The adapter stores a REFERENCE, not a copy: songs added to the graph
//   later are seen automatically, and `graph` must outlive the adapter.
//   (Don't build one from a temporary, e.g. GraphAdapter<G>(makeGraph()).)
// - It's a template, so its code lives here in the header; there is nothing
//   to add to the Makefile.
// - Cost per call: getNeighbors() plus O(d) to copy d edges.
// ----------------------------------------------------------------------------
template <typename Graph>
class GraphAdapter : public GraphView {
    static_assert(graph_contract::HasGetNeighbors<Graph>::value,
                  "GraphAdapter<Graph>: Graph needs a const member function "
                  "getNeighbors(const std::string&). See THE SIMILARITYGRAPH CONTRACT "
                  "in Recommender.h.");

public:
    //   graph   the graph to read from; it must outlive this adapter
    explicit GraphAdapter(const Graph& graph) : graph_(graph) {}

    // Returns graph.getNeighbors(songId), converted to WeightedEdge.
    // An unknown or isolated ID gives an empty vector (if the graph follows
    // the contract).
    std::vector<WeightedEdge> neighborsOf(const std::string& songId) const override {
        // The type of one element of whatever getNeighbors() returns.
        using EdgeType = std::decay_t<decltype(*std::begin(graph_.getNeighbors(songId)))>;
        static_assert(graph_contract::IsEdgeLike<EdgeType>::value,
                      "GraphAdapter<Graph>: getNeighbors() must return edges with a "
                      "std::string `to` and a numeric `weight`. See THE "
                      "SIMILARITYGRAPH CONTRACT in Recommender.h.");

        std::vector<WeightedEdge> out;
        for (const auto& edge : graph_.getNeighbors(songId)) {
            out.push_back(WeightedEdge{edge.to, static_cast<double>(edge.weight)});
        }
        return out;
    }

private:
    const Graph& graph_;  // the wrapped graph (not owned, not copied)
};

// ----------------------------------------------------------------------------
// The result of pickNext()
// ----------------------------------------------------------------------------

// Which step of the algorithm produced the pick. The player can ignore it;
// it's mainly there so the tests can check that the right step was used.
enum class PickSource {
    None,             // nothing to play (empty catalog)
    DirectNeighbor,   // step 1: greedy, best unplayed neighbor
    GraphSearch,      // step 2: BFS through the graph
    CatalogFallback,  // step 3: next unplayed song in catalog order
    Replay            // single-song catalog: the seed is the only option
};

// The answer from pickNext(). Always check `found` before using `songId`.
struct Recommendation {
    bool found = false;     // false only when the catalog is empty
    std::string songId;     // the song to play next, e.g. "S002" ("" if !found)

    // Plain-English explanation to show the user. ALWAYS filled in, even when
    // found == false. Examples:
    //   Similar to "Blinding Lights" (score 7): same artist (The Weeknd), shared tags: retro
    //   All neighbors of "Blinding Lights" have played; closest unplayed song is 2 hops away, via "Midnight City"
    //   No previous song to follow; next unplayed song in the catalog
    // After a reset it starts with "Every song has played, so starting a new cycle. ".
    std::string reason;

    PickSource source = PickSource::None;  // which step chose the song
    int hops = 0;           // graph distance from the seed (1 = direct neighbor); 0 if not via the graph
    bool didReset = false;  // true if the played set was cleared to make this pick
};

// ----------------------------------------------------------------------------
// Recommender
// Holds the "already played this round" set and chooses the next song.
// Create ONE per player session and keep it alive: the played set is its
// memory. Copying it is allowed (it copies the set).
// ----------------------------------------------------------------------------
class Recommender {
public:
    // Records that a song has played, so pickNext() won't choose it again
    // this round.
    //   songId   the song's ID, e.g. "S001"
    // Edge cases: "" is ignored. Marking an ID twice has no extra effect. An
    // ID that isn't in the catalog is stored but never affects a pick.
    // O(1) average.
    void markPlayed(const std::string& songId);

    // Returns true if songId has been marked played since the last reset.
    // Exact, case-sensitive match: "s001" is not "S001". O(1) average.
    bool isPlayed(const std::string& songId) const;

    // Forgets every played song (starts a new round). pickNext() already does
    // this by itself when the whole catalog has played; call it yourself only
    // to restart autoplay from scratch, e.g. after reloading the catalog.
    // O(number of marked songs).
    void resetPlayed();

    // Returns how many song IDs are currently marked played. O(1).
    std::size_t playedCount() const;

    // Chooses the song to autoplay after seedSongId (steps 1-4 above).
    //   seedSongId   the song that just played: the top of the history stack,
    //                or "" if nothing has played yet
    //   graph        the similarity graph, e.g. GraphAdapter<SimilarityGraph>
    //   catalog      every song that exists; the pick always comes from it
    // Returns: a Recommendation. found == true and songId names a catalog song
    //   whenever the catalog isn't empty. reason is always filled in.
    // Side effects: marks the seed (if it's in the catalog) and the picked
    //   song as played. May clear the played set first (didReset == true).
    //   The graph and the catalog are only read, never changed.
    // Edge cases:
    //   empty catalog          -> found == false, nothing is marked
    //   "" or unknown seed     -> first unplayed song in catalog order
    //   seed with no edges     -> first unplayed song in catalog order
    //   everything has played  -> new round; the seed isn't picked again
    //                             right away (unless it's the only song)
    //   single-song catalog    -> that song again (source == Replay)
    //   self-loops, NaN scores, edges to IDs not in the catalog -> ignored
    //   tied scores            -> the smaller song ID wins (deterministic)
    // Example:
    //   std::string seed = history.empty() ? "" : history.top();
    //   Recommendation next = recommender.pickNext(seed, graphView, catalog);
    //   if (next.found) { play(next.songId); std::cout << next.reason << '\n'; }
    Recommendation pickNext(const std::string& seedSongId,
                            const GraphView& graph,
                            const Catalog& catalog);

private:
    // True if at least one catalog song isn't in playedIds_ yet. O(n).
    bool catalogHasUnplayed(const Catalog& catalog) const;

    std::unordered_set<std::string> playedIds_;  // IDs played in the current round
};

#endif // SPOTILITE_RECOMMENDER_H
