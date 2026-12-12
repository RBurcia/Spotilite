// ============================================================================
// FavoritesBST.h: the user's favorite songs, kept in a hand-written
//                 binary search tree (BST)
// Owner: Nicolas
// ============================================================================
//
// WHAT THIS FILE IS
//   When the user marks a song as a favorite, it goes into this tree. The tree
//   can list all favorites in alphabetical order A-Z at any time, without ever
//   calling a sort function. It's written by hand (no std::set / std::map) so
//   the BST algorithms are visible in the code.
//
// WHAT A BINARY SEARCH TREE IS
//   Each node holds one song and has up to two children. Every node follows
//   the BST rule:
//     - everything in its LEFT subtree comes BEFORE it alphabetically
//     - everything in its RIGHT subtree comes AFTER it alphabetically
//
//   Example after inserting Mango, Fig, Tangerine, Cherry, Honeydew, Peach:
/*
                     mango
                    /     \
                 fig       tangerine
                /   \      /
           cherry honeydew peach
*/
//   To find "honeydew", start at the root and go left or right at each node
//   depending on whether "honeydew" comes before or after it:
//   mango -> (before, go left) fig -> (after, go right) honeydew. Found.
//   Each step goes one level down, so a search looks at a single path instead
//   of every node.
//
// WHY THE IN-ORDER TRAVERSAL IS ALPHABETICAL
//   An in-order traversal visits: left subtree, then the node, then the right
//   subtree. By the BST rule the left subtree holds everything smaller and the
//   right subtree everything larger, so the nodes come out in sorted order:
//   cherry, fig, honeydew, mango, peach, tangerine.
//
// THE KEY: NORMALIZED TITLE
//   Nodes are ordered by the song's title after loader::normalizeTitle()
//   (lowercased, extra spaces removed). So "Mango", "mango" and " MANGO " are
//   the same favorite, a search can be typed in any capitalization, and
//   lowercase titles like "bad guy" sort with the other B's.
//
// HOW FAST IS IT? (n = number of favorites, h = height of the tree)
//   insert / search / remove   O(h): they follow one root-to-leaf path
//   inOrder / copy / clear     O(n): they visit every node once
//   If songs arrive in random order the tree stays bushy and h is about
//   log2(n) (about 6 levels for 50 songs). If they arrive already sorted
//   (A, B, C, ...) every node goes to the right of the previous one, the tree
//   becomes a straight line, and h = n. This tree doesn't rebalance itself.
//
// MEMORY: WHO FREES THE NODES? (the Rule of Five)
//   Nodes are created with `new`, so the tree must `delete` them itself. A
//   class that owns raw memory needs all five of these special members, or
//   copying it goes wrong:
//     1. destructor       frees every node when the tree goes away
//     2. copy constructor builds a full, separate copy of every node (deep copy)
//     3. copy assignment  replaces this tree's nodes with a deep copy of another's
//     4. move constructor takes over another tree's nodes, no copying needed
//     5. move assignment  frees this tree's nodes, then takes over another's
//   Without (2) and (3), C++ would copy only the root POINTER, so two trees
//   would share the same nodes. When both destructors run, each node would be
//   deleted twice and the program could crash (a "double free"). The unit tests
//   check that copies are independent and that no nodes are left behind.
// ============================================================================

#ifndef SPOTILITE_FAVORITES_BST_H
#define SPOTILITE_FAVORITES_BST_H

#include "Song.h"

#include <cstddef>  // std::size_t
#include <iosfwd>   // std::ostream (forward declaration only)
#include <string>
#include <vector>

class FavoritesBST {
public:
    // Creates an empty tree (root_ = nullptr, size_ = 0).
    FavoritesBST() = default;

    // Frees every node. O(n).
    ~FavoritesBST();

    // ---- Copying and moving (see "the Rule of Five" above) ----
    // Copies are DEEP: the new tree has its own nodes, so changing one tree
    // never affects the other. Moves just hand over the nodes.
    //   FavoritesBST b(a);             copy constructor, O(n)
    //   b = a;                         copy assignment, O(n); self-assignment is safe
    //   FavoritesBST b(std::move(a));  move constructor, O(1)
    //   b = std::move(a);              move assignment, O(size of b's old tree)
    // After a move, the moved-from tree is empty but still usable.
    FavoritesBST(const FavoritesBST& other);
    FavoritesBST& operator=(const FavoritesBST& other);
    FavoritesBST(FavoritesBST&& other) noexcept;
    FavoritesBST& operator=(FavoritesBST&& other) noexcept;

    // ---- Main operations ----

    // Adds a song to the favorites.
    //   song     the song to add; the tree stores its own COPY, so it doesn't
    //            matter what happens to the original afterwards
    // Returns: true if it was added; false (and nothing changes) if the title
    //   is blank, or a favorite with the same title (ignoring case and extra
    //   spaces) already exists.
    // O(h), h = height of the tree.
    bool insert(const Song& song);

    // Removes a favorite.
    //   title    the song's title, in any capitalization/spacing
    // Returns: true if it was removed; false if no favorite has that title
    //   (including "" and an empty tree). Handles a node with 0, 1 or 2
    //   children, the root included. O(h).
    bool remove(const std::string& title);

    // Finds a favorite.
    //   title    the song's title, in any capitalization/spacing
    // Returns: a pointer to the stored song, or nullptr if it isn't a
    //   favorite. The pointer is valid until that song is removed or the tree
    //   is cleared/destroyed/assigned to. O(h).
    const Song* search(const std::string& title) const;

    // Returns true if a favorite has this title (any capitalization/spacing).
    // Same as search(title) != nullptr. O(h).
    bool contains(const std::string& title) const;

    // Returns every favorite in title order A-Z, produced by an in-order
    // traversal (no sorting needed). Empty tree -> empty vector. O(n).
    std::vector<Song> inOrder() const;

    // Prints the favorites A-Z: a heading "Favorites A-Z (n)" followed by the
    // same table layout as Catalog::printSongs().
    //   out      where to print, usually std::cout
    // Edge case: an empty tree prints the heading and "(no favorites yet)".
    void printInOrder(std::ostream& out) const;

    // ---- Information ----

    // Returns the number of favorites. O(1).
    std::size_t size() const;

    // Returns true if there are no favorites. O(1).
    bool isEmpty() const;

    // Returns the number of levels in the tree: 0 when empty, 1 for a single
    // node. Used by the tests to check the tree's shape after removals. O(n).
    int height() const;

    // Removes (and frees) every favorite. The tree can be used again. O(n).
    void clear();

    // Returns the number of nodes currently allocated by ALL FavoritesBST
    // objects together. Every `new` adds 1 and every `delete` subtracts 1, so
    // once every tree is destroyed it must be back to 0. The unit tests use
    // it to prove there are no memory leaks.
    static std::size_t liveNodeCount();

private:
    // One node of the tree. Each node stores its own copy of the Song, so the
    // favorites list doesn't depend on the Catalog keeping its data in place.
    struct Node {
        std::string key;       // normalized title, used for ALL comparisons
        Song song;             // the full song, for search results and printing
        Node* left = nullptr;  // subtree of titles that come before `key`
        Node* right = nullptr; // subtree of titles that come after `key`
    };

    // Every node is created and freed through these two functions, which keeps
    // liveNodes_ accurate. Nothing else in the class calls new/delete directly.
    static Node* makeNode(const std::string& key, const Song& song);
    static void freeNode(Node* node);
    static std::size_t liveNodes_;  // shared by all trees (static)

    // Recursive helpers. They're static because they work on a subtree
    // given as a parameter, not on `this` tree's root.
    static Node* copyTree(const Node* source);  // deep copy of a subtree, returns its root
    static void destroyTree(Node* node);        // frees a whole subtree

    // Removes `key` from the subtree whose root pointer is `node`.
    // `Node*&` is a REFERENCE TO THE POINTER that points at this subtree (the
    // parent's left/right field, or root_), so assigning to `node` relinks the
    // parent directly. See FavoritesBST.cpp for the three removal cases.
    static bool removeNode(Node*& node, const std::string& key);

    static void collectInOrder(const Node* node, std::vector<Song>& out);
    static int heightOf(const Node* node);

    // Walks down from the root comparing keys; returns the node or nullptr.
    const Node* findNode(const std::string& key) const;

    Node* root_ = nullptr;  // top of the tree; nullptr means the tree is empty
    std::size_t size_ = 0;  // kept up to date so size() is O(1)
};

#endif // SPOTILITE_FAVORITES_BST_H
