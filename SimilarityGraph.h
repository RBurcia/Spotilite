// ============================================================================
// SimilarityGraph.h: which songs sound alike, and how much
// Owner: Roberto
// ============================================================================
//
// WHAT THIS FILE IS
//   An undirected, weighted graph. Every song is a node; two songs are joined
//   by an edge when they have something in common. The edge's weight is a
//   similarity score: the higher it is, the more alike the two songs are.
//   The Recommender (autoplay) reads this graph through GraphAdapter to pick
//   the next song.
//
// HOW THE SCORE IS COMPUTED (score())
//     +3  same artist (ignoring case)
//     +2  same genre
//     +1  for every tag both songs have
//   Songs with a score of 0 have nothing in common and get NO edge.
//   Example: Blinding Lights and Save Your Tears are both The Weeknd (+3),
//   both pop (+2) and share "retro" and "synth" (+2) -> an edge of weight 7.
//
// HOW IT IS STORED: an adjacency list
//   std::unordered_map<std::string, std::vector<Edge>>
//     "S001" -> [ {S002, 7}, {S003, 4}, ... ]
//     "S002" -> [ {S001, 7}, ... ]
//   Each edge is stored twice (once from each end), so getNeighbors() of
//   either song sees it. A hash map keyed by song ID makes finding a song's
//   list O(1) on average.
//
// FOLLOWS THE SIMILARITYGRAPH CONTRACT in Recommender.h:
//   Edge has `to` and `weight`, and getNeighbors() is const and never throws.
//
// COST (V = songs, E = edges, d = neighbors of one song, t = tags per song)
//   addSong          O(V * t^2): compares the new song with every song already in
//                    the graph (t is 4-5, so in practice O(V))
//   buildFromCatalog O(V^2 * t^2)
//   getNeighbors     O(1) average; returns a reference, so no copy
//   score            O(t^2)
//   Memory           O(V + E)
// ============================================================================

#ifndef SPOTILITE_SIMILARITY_GRAPH_H
#define SPOTILITE_SIMILARITY_GRAPH_H

#include "Song.h"

#include <cstddef>        // std::size_t
#include <string>
#include <unordered_map>  // adjacency list: song ID -> its edges
#include <vector>

class Catalog;  // forward declaration: only buildFromCatalog() needs it

// One edge as seen from one song: "song `to` is `weight` similar to me".
struct Edge {
    std::string to;      // neighbor song ID, e.g. "S002"
    double weight = 0;   // similarity score (always > 0 in this graph)
};

class SimilarityGraph {
public:
    // Points for each kind of match (see the top of this file).
    static constexpr int kSameArtist = 3;
    static constexpr int kSameGenre = 2;
    static constexpr int kPerSharedTag = 1;

    // Returns the similarity score of two songs: 0 means nothing in common.
    // Symmetric: score(a, b) == score(b, a). A song compared with itself
    // isn't special-cased; the graph simply never calls it that way.
    static int score(const Song& a, const Song& b);

    // Adds a song as a new node and connects it to every song already in the
    // graph that it scores above 0 with (edges go both ways).
    //   song     a song from the Catalog (e.g. AddSongResult::song)
    // Returns: true if it was added; false if its ID is blank or already in
    //   the graph (nothing changes in that case).
    bool addSong(const Song& song);

    // Clears the graph, then adds every song in the catalog, in catalog order.
    void buildFromCatalog(const Catalog& catalog);

    // Every edge leaving songId, in the order they were created.
    // Returns an EMPTY list for an unknown ID or a song with no edges; never
    // throws. The reference stays valid until the graph is changed.
    const std::vector<Edge>& getNeighbors(const std::string& songId) const;

    // Returns true if songId is a node of the graph.
    bool contains(const std::string& songId) const;

    // Number of songs (nodes). O(1).
    std::size_t nodeCount() const;

    // Number of undirected edges (each pair of linked songs counts once). O(1).
    std::size_t edgeCount() const;

    // Removes every node and edge.
    void clear();

private:
    // The adjacency list: song ID -> edges leaving that song.
    std::unordered_map<std::string, std::vector<Edge>> adjacency_;

    // A copy of every song in the graph, in the order added, so addSong() can
    // compare a new song with all the old ones without needing the Catalog.
    std::vector<Song> songs_;

    std::size_t edgeCount_ = 0;
};

#endif // SPOTILITE_SIMILARITY_GRAPH_H
