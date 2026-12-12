# Spotilite

Spotilite is a console music player written in C++17 for CS 210. It loads a 50-song catalog from a CSV file. From a 10-option menu you can:

- browse the catalog in four orders, search by title and add songs
- play songs, with a queue and a history
- keep favorites sorted A–Z in a hand-written binary search tree
- let autoplay pick the next song from a similarity graph, with no repeats until the whole catalog has played; every pick explains why it was chosen

| Team member | Part |
|---|---|
| Nicolas | Catalog and CSV loading, favorites BST, autoplay Recommender, data, unit tests, Makefile, README |
| Roberto | Menu (`main.cpp`), Player (queue and history), SimilarityGraph |

## Contents

1. [Features: the 10-option menu](#1-features-the-10-option-menu)
2. [Build and run](#2-build-and-run)
3. [Tests](#3-tests)
4. [Data structures and algorithms](#4-data-structures-and-algorithms)
5. [How autoplay picks a song](#5-how-autoplay-picks-a-song)
6. [Data file format](#6-data-file-format)
7. [Design notes and limitations](#7-design-notes-and-limitations)
8. [Teammate integration guide (how to wire Player and main.cpp)](#8-teammate-integration-guide-how-to-wire-player-and-maincpp)

## 1. Features: the 10-option menu

```
========== Spotilite ==========
 1. Browse the catalog
 2. Search for a song by title
 3. Play a song
 4. Add a song to the queue
 5. Play next (queue, then autoplay)
 6. Previous song
 7. Add a new song to the catalog
 8. Add a song to favorites
 9. Remove a song from favorites
10. Show favorites A-Z
 0. Quit
```

| # | Option | What it does | Main code |
|---|---|---|---|
| 1 | Browse the catalog | Lists every song in one of four orders: newest added, oldest added, title A–Z or title Z–A. | `Catalog::printBrowse` |
| 2 | Search by title | Finds a song by title in O(1) average time. Case and extra spaces don't matter: `bad guy`, `BAD GUY` and `  Bad   Guy ` all match. | `Catalog::findByTitle` |
| 3 | Play a song | Plays a song, pushes it onto the history stack and marks it as played so autoplay won't repeat it. | Player, `Recommender::markPlayed` |
| 4 | Add to queue | Queues a song to play after the current one. | Player |
| 5 | Play next | Plays the next queued song. When the queue is empty, autoplay picks the most similar unplayed song and prints why, for example `Similar to "Blinding Lights" (score 7): same artist (The Weeknd), same genre (pop), shared tags: retro, synth`. | Player, `Recommender::pickNext` |
| 6 | Previous song | Goes back to the song before the current one, using the history stack. | Player |
| 7 | Add a new song | Checks the input, gives the song the next ID (`S051`, `S052`, ...) and connects it in the similarity graph. | `Catalog::addSong`, SimilarityGraph |
| 8 | Add to favorites | Inserts the song into the favorites BST. Duplicates are refused. | `FavoritesBST::insert` |
| 9 | Remove from favorites | Removes a favorite by title in any capitalization. Handles nodes with 0, 1 or 2 children. | `FavoritesBST::remove` |
| 10 | Show favorites A–Z | Prints the favorites alphabetically using an in-order traversal, with no sorting. | `FavoritesBST::printInOrder` |
| 0 | Quit | Exits the program. | `main.cpp` |

> The menu itself is in `main.cpp` (Roberto). If its numbering ends up different from this table, update the table to match.

Other features:

- **Catalog:** 50 real songs across 13 genres in `data/songs.csv`. Every song has 4–5 tags, which gives the similarity graph plenty of edges.
- **Robust loading:**
  - Handles quoted fields with commas, Windows line endings and a UTF-8 byte-order mark, trims whitespace, and parses numbers without throwing.
  - A bad row is skipped and reported with its line number, and the rest of the file still loads.
- **No repeats:** autoplay plays every song once before any song plays again, and the song that just played never comes straight back.

## 2. Build and run

You need `g++` with C++17 support and GNU make. **On Windows, type `mingw32-make` wherever this README says `make`.** The commands work from PowerShell, cmd and Git Bash. Run them from the project root.

| Command | What it does |
|---|---|
| `make` | Builds `spotilite` (`spotilite.exe` on Windows) from every top-level `.cpp` file |
| `make run` | Builds, then starts the player |
| `make test_nicolas` | Builds and runs Nicolas's unit tests. Doesn't need any of Roberto's files. |
| `make test` | Runs every test target |
| `make clean` | Deletes `.o`, `.d` and executable files |

Until `main.cpp` exists, `make` stops with `main.cpp not found yet - it is Roberto's part. Run 'make test_nicolas' ...` instead of a linker error.

Start the player from the project root: it loads `data/songs.csv` using a path relative to the folder it's run from.

Compiler flags: `-std=c++17 -Wall -Wextra -pedantic -g`.

## 3. Tests

```sh
make test_nicolas
```

Expected result (the last line):

```
1211/1211 checks passed. ALL TESTS PASSED
```

The test program exits with code 0 when everything passes and 1 if any check fails, so `make` reports failures as errors. It compiles with no warnings under `-Wall -Wextra -pedantic`.

| Group | What's covered |
|---|---|
| Text helpers | trimming, lowercasing, title normalization, tag parsing, safe integer parsing, CSV field splitting |
| Catalog loading | the real 50-song file; a missing file; malformed rows (wrong field count, bad numbers, out-of-range values, duplicate IDs and titles, unclosed quotes); a byte-order mark; CRLF line endings; bad or missing headers |
| Browse and add | all four orders, case-insensitive sorting, `addSong` validation, sequential IDs |
| Favorites BST | insert, duplicates, search, A–Z traversal, removing a leaf, a node with one child, a node with two children and the root; an empty tree; deep copy and move; a node counter that proves nothing leaks |
| Recommender | greedy pick, skipping played songs, tie-breaking, BFS fallback, catalog fallback, isolated and unknown seeds, empty and single-song catalogs, several full cycles with no repeats, autoplay over all 50 songs |
| Graph adapter | a fake `SimilarityGraph` written exactly like [the contract](#83-the-similaritygraph-contract) gives the same picks as the test graph; also checks `int` weights, extra edge fields, and `getNeighbors` returning a reference |

To build the tests without make:

```sh
g++ -std=c++17 -Wall -Wextra tests/nicolas_tests.cpp Loader.cpp FavoritesBST.cpp Recommender.cpp -o nicolas_tests
./nicolas_tests                    # uses data/songs.csv
./nicolas_tests path/to/songs.csv  # or another catalog
```

**VS Code:** the ▶ Run button compiles only the open file, so on `nicolas_tests.cpp` it fails with `undefined reference to Catalog::...` linker errors. Use `mingw32-make test_nicolas` in the terminal instead. Alternatively, add `${workspaceFolder}\Loader.cpp`, `${workspaceFolder}\FavoritesBST.cpp` and `${workspaceFolder}\Recommender.cpp` to the `args` of the build task in `.vscode/tasks.json`.

## 4. Data structures and algorithms

Notation:

| Symbol | Meaning |
|---|---|
| n | songs in the catalog |
| f | favorites |
| h | height of the favorites tree: about log₂ f on average, f in the worst case |
| V, E | songs and edges in the similarity graph |
| d | neighbors of one song |
| L | length of one title or line |
| t | tags on one song |

| Role | C++ type / algorithm | Time | Space | File |
|---|---|---|---|---|
| Catalog in insertion order (browse newest/oldest) | `std::vector<Song>` | append O(1) amortized, scan O(n) | O(n) | Loader |
| Find a song by ID | `std::unordered_map<std::string, Song>` | O(1) average, O(n) worst | O(n) | Loader |
| Find a song by title | `std::unordered_map<std::string, std::string>` (normalized title → ID) | O(L) to normalize, then O(1) average | O(n) | Loader |
| Load the CSV | single-pass, quote-aware parser; `std::from_chars` for numbers | O(total characters) | O(n) | Loader |
| Browse newest / oldest | reversed copy or plain copy of the vector | O(n) | O(n) for the returned copy | Loader |
| Browse title A–Z / Z–A | `std::sort` with a case-insensitive comparator | O(n log n) | O(n) for the returned copy | Loader |
| Add a song | validate, then `push_back` plus 2 hash-map inserts | O(1) average, plus O(L + t) to clean the input | O(1) per song | Loader |
| Next song ID | running maximum of the `S<number>` IDs | O(1) | O(1) | Loader |
| Favorites | hand-written BST (`Node*` with `left`/`right`), keyed by normalized title | see the rows below | O(f) | FavoritesBST |
| Insert / search a favorite | iterative walk down one root-to-leaf path | O(h) | O(1) extra | FavoritesBST |
| Remove a favorite | recursive; a node with 2 children is replaced by its in-order successor | O(h) | O(h) call stack | FavoritesBST |
| Favorites A–Z | recursive in-order traversal (left, node, right) | O(f) | O(f) output, O(h) stack | FavoritesBST |
| Copy / free the tree | pre-order deep copy, post-order delete (Rule of Five) | O(f) | O(f) for a copy, O(h) stack | FavoritesBST |
| Move the tree | hand over the root pointer | O(1) | O(1) | FavoritesBST |
| Songs played this round | `std::unordered_set<std::string>` | O(1) average | O(n) | Recommender |
| Autoplay step 1: greedy | one pass over the neighbors, keeping the best unplayed one | O(d) | O(d) | Recommender |
| Autoplay step 2: BFS | `std::queue` plus an `unordered_set` of visited songs; neighbors sorted strongest first | O(V + E log d) | O(V) | Recommender |
| Autoplay step 3: catalog fallback | first unplayed song in catalog order | O(n) | O(1) | Recommender |
| Autoplay step 4: reset check | scan the catalog for an unplayed song | O(n) | O(1) | Recommender |
| `pickNext` overall | steps 1–4 | O(n + V + E log d) | O(V + d) | Recommender |
| Graph access | `GraphView` (abstract class) plus the `GraphAdapter<G>` template | O(d) per call, plus the graph's own lookup | O(d) | Recommender |
| Play history | `std::stack<std::string>` *(expected, Roberto to confirm)* | push / pop / top O(1) | O(songs played) | Player |
| Play queue | `std::queue<std::string>` *(expected, Roberto to confirm)* | push / pop O(1) | O(queued songs) | Player |
| Similarity graph | adjacency list `std::unordered_map<std::string, std::vector<Edge>>` *(expected, Roberto to confirm)* | `getNeighbors` O(1) average plus O(d) to copy; build O(n²·t) | O(V + E) | SimilarityGraph |

## 5. How autoplay picks a song

`Recommender::pickNext(seedId, graph, catalog)` marks the seed (the song that just played, at the top of the history stack) and the song it picks as played. It tries these steps in order:

1. **Greedy:** pick the seed's highest-scoring neighbor that hasn't played yet. On a tie, the smaller ID wins.
2. **BFS:** if every neighbor has played, search outward from the seed one ring at a time and pick the closest unplayed song (fewest hops).
3. **Catalog fallback:** if no unplayed song is connected to the seed, or the seed is isolated, unknown or `""`, pick the next unplayed song in catalog order.
4. **Reset:** if every song has played, clear the played set but keep the seed marked so it doesn't play twice in a row, then pick again.

It always returns, and it returns `found == false` only when the catalog is empty. In a single-song catalog it replays that song. Self-loops, `NaN` scores and edges to IDs that aren't in the catalog are ignored.

## 6. Data file format

`data/songs.csv`:

```
id,title,artist,album,genre,tags,year,bpm
S001,Blinding Lights,The Weeknd,After Hours,pop,upbeat;retro;driving;synth;night,2019,171
S042,"Take Me Home, Country Roads",John Denver,"Poems, Prayers & Promises",country,nostalgic;acoustic;roadtrip;singalong,1971,82
```

- The header row must be exactly `id,title,artist,album,genre,tags,year,bpm`.
- Tags are separated by `;`. They're lowercased and duplicates are removed when the file loads.
- Put a field in double quotes if it contains a comma. Write a literal quote as `""`.
- Valid ranges: year 1900–2100, BPM 1–400. IDs must be unique, and so must titles (ignoring case).

## 7. Design notes and limitations

- **Three structures for one catalog.** The vector keeps insertion order for browsing. The two hash maps give O(1) lookup by ID and by title. All three are updated in one private function, so they can't get out of sync. The cost is a second copy of each `Song` in memory.
- **The favorites BST is not self-balancing.** Adding favorites in alphabetical order makes it a linked list (h = f), so operations become O(f). With a handful of favorites this doesn't matter, and the hand-written tree is what the assignment asks for.
- **The Recommender doesn't depend on SimilarityGraph.** It reads the graph only through the `GraphView` interface, so it was built and fully tested with fake graphs before the real graph existed.
- **The played set only lasts for the session.** It isn't saved when the program exits.

## 8. Teammate integration guide (how to wire Player and main.cpp)

This section is for Roberto. Everything in it can be used from the headers alone; you don't need to read any of Nicolas's `.cpp` files. Every public method has a comment above it in its header covering parameters, return value and edge cases.

### 8.1 File ownership map

| File | Owner | Status | What it is |
|---|---|---|---|
| `Song.h` | Nicolas | Ready, **frozen** | The `Song` struct every module shares. Don't change it without telling Nicolas. |
| `Loader.h` / `Loader.cpp` | Nicolas | Ready | `Catalog`: CSV loading, lookup by ID/title, 4 browse orders, `addSong`; `loader::` text helpers |
| `FavoritesBST.h` / `FavoritesBST.cpp` | Nicolas | Ready | `FavoritesBST`: insert, remove, search, A–Z listing |
| `Recommender.h` / `Recommender.cpp` | Nicolas | Ready | `Recommender` (autoplay), `GraphView`, `GraphAdapter<G>`, and the SimilarityGraph contract |
| `data/songs.csv` | Nicolas | Ready | 50 songs. Nicolas's tests depend on it, so don't edit it. |
| `tests/nicolas_tests.cpp` | Nicolas | Ready | 1,211 checks; run with `make test_nicolas` |
| `Makefile` | Nicolas | Ready | Builds every top-level `.cpp` automatically, so new files need no Makefile edits. To add your tests, see [8.5](#85-verify-everything-after-integration). |
| `README.md` | Nicolas | Ready | This file |
| `main.cpp` | Roberto | **To write** | Menu loop; creates the Catalog, graph, favorites, Recommender and Player |
| `Player.h` / `Player.cpp` | Roberto | **To write** | Queue, history stack, play / next / previous |
| `SimilarityGraph.h` / `SimilarityGraph.cpp` | Roberto | **To write** | The graph; must follow [the contract](#83-the-similaritygraph-contract) |
| Roberto's tests | Roberto | **To write** | Add them to `make test` |

### 8.2 What to include

| You need | `#include` | Gives you |
|---|---|---|
| The song record | `"Song.h"` | `Song` |
| The catalog | `"Loader.h"` (also includes `Song.h`) | `Catalog`, `BrowseOrder`, `LoadResult`, `AddSongResult`, `loader::parseTags`, `loader::parseInt`, `loader::trim`, `loader::describeSong` |
| Favorites | `"FavoritesBST.h"` | `FavoritesBST` |
| Autoplay | `"Recommender.h"` (also includes `Loader.h`) | `Recommender`, `Recommendation`, `GraphView`, `WeightedEdge`, `GraphAdapter<G>` |

Every header compiles on its own and has an include guard, so you can include them in any order and as many times as you like. None of them has a `using namespace`.

### 8.3 The SimilarityGraph contract

`Recommender` needs exactly one thing from the graph. Write `SimilarityGraph.h` with at least this:

```cpp
struct Edge {
    std::string to;   // ID of the neighbor song, e.g. "S002"
    double weight;    // similarity score: higher = more similar (int also works)
};

class SimilarityGraph {
public:
    // Every edge leaving songId. Must be const. An unknown ID or a song with
    // no edges returns an empty vector; it must not throw (use find(), not at()).
    // Returning const std::vector<Edge>& instead also works.
    std::vector<Edge> getNeighbors(const std::string& songId) const;

    // ...anything else you need: addSong(const Song&), build from the catalog, etc.
};
```

Then connect it in one line, where you call autoplay:

```cpp
GraphAdapter<SimilarityGraph> graphView(graph);   // from Recommender.h; no copy, no cost
Recommendation next = recommender.pickNext(seedId, graphView, catalog);
```

Notes on the contract:

- **What the Recommender handles for you:** edge order, one-way edges, duplicate edges, self-loops, edges to IDs that aren't in the catalog and `NaN` weights. You don't need to filter any of these out.
- **Wrong names give a clear error.** If the method or fields are named differently, the compiler stops with a readable message, for example: `GraphAdapter<Graph>: Graph needs a const member function getNeighbors(const std::string&). See THE SIMILARITYGRAPH CONTRACT in Recommender.h.`
- **Lifetime:** `GraphAdapter` keeps a reference to `graph`. Songs you add to the graph later are seen automatically, but `graph` must stay alive while the adapter is used.

If you'd rather keep different names, skip `GraphAdapter` and write your own small adapter in one of your own files. This one is for a graph with `neighbors(id)` and edges `{songId, score}`:

```cpp
class MyGraphView : public GraphView {
public:
    explicit MyGraphView(const SimilarityGraph& graph) : graph_(graph) {}

    std::vector<WeightedEdge> neighborsOf(const std::string& songId) const override {
        std::vector<WeightedEdge> out;
        for (const auto& edge : graph_.neighbors(songId)) {
            out.push_back({edge.songId, static_cast<double>(edge.score)});
        }
        return out;
    }

private:
    const SimilarityGraph& graph_;
};
```

A third option is to make `SimilarityGraph` inherit from `GraphView` and override `neighborsOf`. You can then pass `graph` straight to `pickNext`.

### 8.4 Usage snippets

The snippets below are complete functions that you can paste into `main.cpp` / `Player.cpp` and adapt. They were compiled and run against a stand-in `SimilarityGraph` that follows the contract. The only names that are yours are `graph.addSong` and wherever you keep the history stack. Rename them to match your code.

**Includes (top of `main.cpp`)**

```cpp
#include "FavoritesBST.h"
#include "Loader.h"
#include "Recommender.h"
#include "SimilarityGraph.h"

#include <iostream>
#include <stack>
#include <string>
```

**Catalog: load the CSV at startup**

```cpp
// Loads data/songs.csv. Returns false if the program can't start.
bool loadCatalog(Catalog& catalog) {
    const LoadResult result = catalog.loadFromFile("data/songs.csv");
    if (!result.ok) {  // missing file or wrong header: the catalog is empty
        for (const std::string& error : result.errors) std::cerr << "Error: " << error << '\n';
        return false;
    }
    for (const std::string& error : result.errors) {  // bad rows were skipped; the rest loaded
        std::cerr << "Warning: skipped " << error << '\n';
    }
    std::cout << "Loaded " << result.loaded << " songs.\n";
    return true;
}
```

**Catalog: search by title (menu 2)**

```cpp
// Case and extra spaces don't matter: "  BAD guy " finds "bad guy".
void searchByTitle(const Catalog& catalog, const std::string& title) {
    const Song* song = catalog.findByTitle(title);
    if (song == nullptr) {
        std::cout << "No song called \"" << title << "\".\n";
        return;
    }
    std::cout << song->id << "  " << loader::describeSong(*song) << '\n';
}
```

**Catalog: browse in the 4 orders (menu 1)**

```cpp
// sortChoice comes from a sub-menu:
// 1 newest added, 2 oldest added, 3 title A-Z, 4 title Z-A.
void browseCatalog(const Catalog& catalog, int sortChoice) {
    switch (sortChoice) {
        case 1: catalog.printBrowse(std::cout, BrowseOrder::NewestAdded); break;
        case 2: catalog.printBrowse(std::cout, BrowseOrder::OldestAdded); break;
        case 3: catalog.printBrowse(std::cout, BrowseOrder::TitleAZ); break;
        case 4: catalog.printBrowse(std::cout, BrowseOrder::TitleZA); break;
        default: std::cout << "Please choose 1-4.\n";
    }
    // Need the songs themselves (e.g. to let the user pick one by number)?
    //   std::vector<Song> list = catalog.browse(BrowseOrder::TitleAZ);
}
```

**Catalog: add a song (menu 7)**

```cpp
// The arguments are exactly what the user typed; tagsText looks like "chill; retro".
void addNewSong(Catalog& catalog, SimilarityGraph& graph,
                const std::string& title, const std::string& artist,
                const std::string& album, const std::string& genre,
                const std::string& tagsText, const std::string& yearText,
                const std::string& bpmText) {
    int year = 0;
    int bpm = 0;
    if (!loader::parseInt(yearText, year) || !loader::parseInt(bpmText, bpm)) {
        std::cout << "Year and BPM must be whole numbers.\n";
        return;
    }
    const AddSongResult added = catalog.addSong(title, artist, album, genre,
                                                loader::parseTags(tagsText), year, bpm);
    if (!added.ok) {  // blank field, duplicate title, year/BPM out of range...
        std::cout << "Song not added: " << added.error << '\n';
        return;
    }
    graph.addSong(added.song);  // Roberto: your method that gives the new song its edges
    std::cout << "Added " << added.song.id << ": " << loader::describeSong(added.song) << '\n';
}
```

**FavoritesBST: add, remove, print A–Z (menu 8, 9, 10)**

```cpp
void addFavorite(FavoritesBST& favorites, const Catalog& catalog, const std::string& title) {
    const Song* song = catalog.findByTitle(title);
    if (song == nullptr) {
        std::cout << "No song called \"" << title << "\".\n";
    } else if (favorites.insert(*song)) {  // stores its own copy of the song
        std::cout << "Added \"" << song->title << "\" to favorites.\n";
    } else {
        std::cout << "\"" << song->title << "\" is already a favorite.\n";
    }
}

void removeFavorite(FavoritesBST& favorites, const std::string& title) {
    if (favorites.remove(title)) {  // any capitalization
        std::cout << "Removed \"" << title << "\" from favorites.\n";
    } else {
        std::cout << "\"" << title << "\" isn't in your favorites.\n";
    }
}

void showFavorites(const FavoritesBST& favorites) {
    favorites.printInOrder(std::cout);  // "Favorites A-Z (n)" + table; in-order traversal
}
```

**Recommender: mark songs as played (in `Player.cpp`)**

```cpp
// Call this whenever ANY song starts playing: picked by the user, taken from
// the queue, or chosen by autoplay.
void playSong(const Song& song, std::stack<std::string>& history, Recommender& recommender) {
    history.push(song.id);            // the top of the history is now this song
    recommender.markPlayed(song.id);  // autoplay won't pick it again this round
    std::cout << "Now playing: " << loader::describeSong(song) << '\n';
}
```

**Recommender: autoplay from the top of the history stack, with the reason (menu 5, empty queue)**

```cpp
void autoplayNext(const Catalog& catalog, const SimilarityGraph& graph,
                  std::stack<std::string>& history, Recommender& recommender) {
    const std::string seed = history.empty() ? "" : history.top();  // "" = nothing played yet
    const GraphAdapter<SimilarityGraph> graphView(graph);
    const Recommendation next = recommender.pickNext(seed, graphView, catalog);
    if (!next.found) {  // only when the catalog is empty
        std::cout << next.reason << '\n';
        return;
    }
    std::cout << "Autoplay: " << next.reason << '\n';  // e.g. Similar to "Blinding Lights" (score 7): ...
    playSong(*catalog.findById(next.songId), history, recommender);  // found => songId is in the catalog
}
```

**Putting it together (`main.cpp`)**

```cpp
int main() {
    Catalog catalog;
    if (!loadCatalog(catalog)) return 1;

    SimilarityGraph graph;
    for (const Song& song : catalog.songs()) graph.addSong(song);  // Roberto: however you build it

    FavoritesBST favorites;
    Recommender recommender;          // create ONE and keep it: it remembers what has played
    std::stack<std::string> history;  // or inside your Player class

    // ...menu loop: read the user's choice and call the functions above...
    return 0;
}
```

Things to keep in mind:

- **Mark every song that plays.** Call `recommender.markPlayed(id)` for every song that starts playing, not only autoplay picks, or autoplay may repeat a song the user just played. (`pickNext` already marks its own pick; marking it again is harmless.)
- **Use one catalog everywhere.** Pass the same `Catalog` object to `pickNext` that the rest of the program uses, so newly added songs can be picked too.
- **New songs need edges too.** After `addSong`, add `added.song` to the graph, or it will only be reached through the catalog fallback.
- **Pointer lifetime.** Pointers returned by `findById` / `findByTitle` stay valid until the catalog is cleared or reloaded. Adding songs doesn't invalidate them.
- **IDs are exact.** `findById` is case-sensitive and doesn't trim. If users type IDs, pass them through `loader::trim` first and use the `S001` form.

### 8.5 Verify everything after integration

Run these from the project root after adding `main.cpp`, `Player.*` and `SimilarityGraph.*` (Windows: `mingw32-make`):

1. **Start clean:** `make clean`.
2. **Nicolas's tests:** `make test_nicolas`. The last line must be `1211/1211 checks passed. ALL TESTS PASSED`.
   - These tests don't link your files, so a failure here means a shared file changed: `Song.h`, `data/songs.csv`, or one of Nicolas's modules.
   - If the output says `cannot open file`, you aren't in the project root.
3. **The whole program:** `make`. It should build `spotilite` with no warnings. If you see `undefined reference to SimilarityGraph::...`, a method is declared in the `.h` but not defined in the `.cpp`. If you see a `GraphAdapter<Graph>` static assertion, check the method and field names against [8.3](#83-the-similaritygraph-contract).
4. **Run it:** `make run`, and try every menu option:
   - Browse in all 4 orders; A–Z should start with `Alright` and end with `Uptown Funk`.
   - Search for `bad guy` in different capitalizations.
   - Add a song: it gets `S051`. Then add a duplicate title and check that it's refused.
   - Add 3 favorites, remove one, and check that the list is still A–Z.
   - Play a song, then press "play next" with an empty queue a few times. Each pick should print a reason and none should repeat.
5. **Add your own tests to `make test`:** in the `Makefile`, change `test: test_nicolas` to `test: test_nicolas test_roberto`. Then add a `test_roberto` rule built like `test_nicolas`, with your test file plus the `.o` files it needs.
6. **Run everything:** `make test`. All suites must pass before submitting.
