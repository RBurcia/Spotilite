// ============================================================================
// main.cpp: Spotilite's menu
// Owner: Roberto
// ============================================================================
//
// Creates the five main objects once and then loops over the menu:
//
//   Catalog          every song (loaded from data/songs.csv)     - Nicolas
//   SimilarityGraph  which songs are alike, built from the catalog - Roberto
//   FavoritesBST     the user's favorites, kept A-Z               - Nicolas
//   Recommender      autoplay: remembers what has played          - Nicolas
//   Player           queue, history, play / next / previous      - Roberto
//
// All input is read a whole line at a time with std::getline and numbers are
// parsed with loader::parseInt, so typing letters where a number is expected
// just prints a message instead of breaking std::cin. If input ends (Ctrl+D /
// Ctrl+Z or a piped file runs out), the program quits cleanly.
// ============================================================================

#include "FavoritesBST.h"
#include "Loader.h"
#include "Player.h"
#include "Recommender.h"
#include "SimilarityGraph.h"

#include <iostream>
#include <string>

namespace {

// Prints `prompt`, then reads one line into `line` (trimmed).
// Returns false if input has ended.
bool readLine(const std::string& prompt, std::string& line) {
    std::cout << prompt;
    if (!std::getline(std::cin, line)) return false;
    line = loader::trim(line);
    return true;
}

void printMenu(const Player& player) {
    std::cout << "\n========== Spotilite ==========\n";
    if (const Song* now = player.current()) {
        std::cout << " Now playing: " << now->title << " - " << now->artist << '\n';
    }
    if (player.queueSize() > 0) {
        std::cout << " Queue: " << player.queueSize() << " song(s)\n";
    }
    std::cout << " 1. Browse the catalog\n"
                 " 2. Search for a song by title\n"
                 " 3. Play a song\n"
                 " 4. Add a song to the queue\n"
                 " 5. Play next (queue, then autoplay)\n"
                 " 6. Previous song\n"
                 " 7. Add a new song to the catalog\n"
                 " 8. Add a song to favorites\n"
                 " 9. Remove a song from favorites\n"
                 "10. Show favorites A-Z\n"
                 " 0. Quit\n";
}

// Loads data/songs.csv. Returns false if the program can't start.
bool loadCatalog(Catalog& catalog) {
    const LoadResult result = catalog.loadFromFile("data/songs.csv");
    if (!result.ok) {  // missing file or wrong header: the catalog is empty
        for (const std::string& error : result.errors) std::cerr << "Error: " << error << '\n';
        std::cerr << "Run Spotilite from the project root so data/songs.csv can be found.\n";
        return false;
    }
    for (const std::string& error : result.errors) {  // bad rows were skipped; the rest loaded
        std::cerr << "Warning: skipped " << error << '\n';
    }
    std::cout << "Loaded " << result.loaded << " songs.\n";
    return true;
}

// Asks for a title and returns the matching song, or nullptr (with a message).
// Sets `inputEnded` if input ran out.
const Song* askForSong(const Catalog& catalog, const std::string& prompt, bool& inputEnded) {
    std::string title;
    if (!readLine(prompt, title)) {
        inputEnded = true;
        return nullptr;
    }
    const Song* song = catalog.findByTitle(title);
    if (song == nullptr) std::cout << "No song called \"" << title << "\".\n";
    return song;
}

void showPlayResult(const PlayResult& result) {
    if (!result.ok) {
        std::cout << result.message << '\n';
        return;
    }
    switch (result.source) {
        case PlaySource::Queue:    std::cout << "From your queue.\n"; break;
        case PlaySource::Autoplay: std::cout << "Autoplay: " << result.message << '\n'; break;
        case PlaySource::Previous: std::cout << "Back to the previous song.\n"; break;
        default: break;
    }
    std::cout << "Now playing: " << loader::describeSong(*result.song) << '\n';
}

// ---- One function per menu option -------------------------------------------

bool browseCatalog(const Catalog& catalog) {  // 1
    std::cout << " 1. Newest added\n 2. Oldest added\n 3. Title A-Z\n 4. Title Z-A\n";
    std::string text;
    if (!readLine("Order: ", text)) return false;
    int choice = 0;
    loader::parseInt(text, choice);
    switch (choice) {
        case 1: catalog.printBrowse(std::cout, BrowseOrder::NewestAdded); break;
        case 2: catalog.printBrowse(std::cout, BrowseOrder::OldestAdded); break;
        case 3: catalog.printBrowse(std::cout, BrowseOrder::TitleAZ); break;
        case 4: catalog.printBrowse(std::cout, BrowseOrder::TitleZA); break;
        default: std::cout << "Please choose 1-4.\n";
    }
    return true;
}

bool searchByTitle(const Catalog& catalog) {  // 2
    bool ended = false;
    if (const Song* song = askForSong(catalog, "Title: ", ended)) {
        std::cout << song->id << "  " << loader::describeSong(*song) << '\n';
    }
    return !ended;
}

bool playSong(const Catalog& catalog, Player& player) {  // 3
    bool ended = false;
    if (const Song* song = askForSong(catalog, "Title to play: ", ended)) {
        showPlayResult(player.play(song->id));
    }
    return !ended;
}

bool addToQueue(const Catalog& catalog, Player& player) {  // 4
    bool ended = false;
    if (const Song* song = askForSong(catalog, "Title to queue: ", ended)) {
        player.enqueue(song->id);
        std::cout << "Queued \"" << song->title << "\" (" << player.queueSize()
                  << " in the queue).\n";
    }
    return !ended;
}

bool addNewSong(Catalog& catalog, SimilarityGraph& graph) {  // 7
    std::string title, artist, album, genre, tagsText, yearText, bpmText;
    if (!readLine("Title: ", title) || !readLine("Artist: ", artist) ||
        !readLine("Album (may be blank): ", album) || !readLine("Genre: ", genre) ||
        !readLine("Tags, separated by ';' (e.g. chill; retro): ", tagsText) ||
        !readLine("Year: ", yearText) || !readLine("BPM: ", bpmText)) {
        return false;
    }
    int year = 0;
    int bpm = 0;
    if (!loader::parseInt(yearText, year) || !loader::parseInt(bpmText, bpm)) {
        std::cout << "Year and BPM must be whole numbers.\n";
        return true;
    }
    const AddSongResult added = catalog.addSong(title, artist, album, genre,
                                                loader::parseTags(tagsText), year, bpm);
    if (!added.ok) {
        std::cout << "Song not added: " << added.error << '\n';
        return true;
    }
    graph.addSong(added.song);  // give the new song its edges
    std::cout << "Added " << added.song.id << ": " << loader::describeSong(added.song) << '\n'
              << "It is similar to " << graph.getNeighbors(added.song.id).size()
              << " other song(s).\n";
    return true;
}

bool addFavorite(const Catalog& catalog, FavoritesBST& favorites) {  // 8
    bool ended = false;
    const Song* song = askForSong(catalog, "Title to favorite: ", ended);
    if (song == nullptr) return !ended;
    if (favorites.insert(*song)) {
        std::cout << "Added \"" << song->title << "\" to favorites.\n";
    } else {
        std::cout << "\"" << song->title << "\" is already a favorite.\n";
    }
    return true;
}

bool removeFavorite(FavoritesBST& favorites) {  // 9
    std::string title;
    if (!readLine("Title to remove from favorites: ", title)) return false;
    if (favorites.remove(title)) {
        std::cout << "Removed \"" << title << "\" from favorites.\n";
    } else {
        std::cout << "\"" << title << "\" isn't in your favorites.\n";
    }
    return true;
}

}  // namespace

int main() {
    Catalog catalog;
    if (!loadCatalog(catalog)) return 1;

    SimilarityGraph graph;
    graph.buildFromCatalog(catalog);

    FavoritesBST favorites;
    Recommender recommender;  // ONE for the whole session: it remembers what has played
    Player player(catalog, graph, recommender);

    bool running = true;
    while (running) {
        printMenu(player);
        std::string text;
        if (!readLine("Choose an option: ", text)) break;  // input ended

        int choice = -1;
        if (!loader::parseInt(text, choice)) {
            std::cout << "Please type a number from 0 to 10.\n";
            continue;
        }

        switch (choice) {
            case 1:  running = browseCatalog(catalog); break;
            case 2:  running = searchByTitle(catalog); break;
            case 3:  running = playSong(catalog, player); break;
            case 4:  running = addToQueue(catalog, player); break;
            case 5:  showPlayResult(player.playNext()); break;
            case 6:  showPlayResult(player.previous()); break;
            case 7:  running = addNewSong(catalog, graph); break;
            case 8:  running = addFavorite(catalog, favorites); break;
            case 9:  running = removeFavorite(favorites); break;
            case 10: favorites.printInOrder(std::cout); break;
            case 0:  running = false; break;
            default: std::cout << "Please type a number from 0 to 10.\n";
        }
    }

    std::cout << "Goodbye!\n";
    return 0;
}
