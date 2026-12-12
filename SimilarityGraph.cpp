// ============================================================================
// SimilarityGraph.cpp: building the similarity graph
// Owner: Roberto
// See SimilarityGraph.h for what the graph is and how scores work.
// ============================================================================

#include "SimilarityGraph.h"

#include "Loader.h"  // Catalog, loader::toLower

#include <algorithm>  // std::find

int SimilarityGraph::score(const Song& a, const Song& b) {
    int total = 0;

    // Artist: compare ignoring case, so "The Weeknd" and "the weeknd" match.
    if (!a.artist.empty() && loader::toLower(a.artist) == loader::toLower(b.artist)) {
        total += kSameArtist;
    }

    // Genre: the Catalog already lowercases genres.
    if (!a.genre.empty() && a.genre == b.genre) {
        total += kSameGenre;
    }

    // Tags: +1 for each tag of a that b also has. The Catalog removes duplicate
    // tags, so a shared tag can't be counted twice. Each song has 4-5 tags, so
    // a nested search is cheap.
    for (const std::string& tag : a.tags) {
        if (std::find(b.tags.begin(), b.tags.end(), tag) != b.tags.end()) {
            total += kPerSharedTag;
        }
    }
    return total;
}

bool SimilarityGraph::addSong(const Song& song) {
    if (song.id.empty() || adjacency_.count(song.id) > 0) {
        return false;  // blank or duplicate ID
    }

    // Create the new node first so it exists even if it gets no edges.
    std::vector<Edge>& newEdges = adjacency_[song.id];

    // Compare with every song already in the graph.
    for (const Song& other : songs_) {
        const int s = score(song, other);
        if (s <= 0) continue;  // nothing in common: no edge

        const double weight = static_cast<double>(s);
        newEdges.push_back(Edge{other.id, weight});          // new -> old
        adjacency_[other.id].push_back(Edge{song.id, weight});  // old -> new
        ++edgeCount_;
    }

    songs_.push_back(song);
    return true;
}

void SimilarityGraph::buildFromCatalog(const Catalog& catalog) {
    clear();
    for (const Song& song : catalog.songs()) {
        addSong(song);
    }
}

const std::vector<Edge>& SimilarityGraph::getNeighbors(const std::string& songId) const {
    // One shared empty list for unknown IDs. find() (not at()) so it never throws.
    static const std::vector<Edge> kNoEdges;
    const auto it = adjacency_.find(songId);
    return it == adjacency_.end() ? kNoEdges : it->second;
}

bool SimilarityGraph::contains(const std::string& songId) const {
    return adjacency_.count(songId) > 0;
}

std::size_t SimilarityGraph::nodeCount() const {
    return adjacency_.size();
}

std::size_t SimilarityGraph::edgeCount() const {
    return edgeCount_;
}

void SimilarityGraph::clear() {
    adjacency_.clear();
    songs_.clear();
    edgeCount_ = 0;
}
