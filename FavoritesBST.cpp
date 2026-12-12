// ============================================================================
// FavoritesBST.cpp: implementation of the favorites binary search tree
// Owner: Nicolas
// See FavoritesBST.h for what a BST is and why the class is built this way.
// ============================================================================
//
// HOW THIS FILE IS ORGANIZED
//   1. Node allocation: makeNode / freeNode (the only new/delete in the class)
//   2. Rule of Five: destructor, copy, move
//   3. Insert and search: walk down one path comparing keys
//   4. Remove: the three cases (0, 1 or 2 children)
//   5. Traversal and info: in-order listing, printing, height, size
//
// A NOTE ON COMPARISONS
//   Nodes are compared using `key` (the normalized title) with std::string's
//   `<` operator. Keys are already lowercase, so plain `<` gives
//   case-insensitive alphabetical order. Two keys are "equal" when neither is
//   less than the other.
// ============================================================================

#include "FavoritesBST.h"
#include "Loader.h"  // loader::normalizeTitle, Catalog::printSongs

#include <algorithm>  // std::max
#include <ostream>
#include <utility>    // std::swap

// ============================================================================
// 1. NODE ALLOCATION (counted so the tests can check for leaks)
// ============================================================================

// Static data members are defined once in a .cpp file.
std::size_t FavoritesBST::liveNodes_ = 0;

FavoritesBST::Node* FavoritesBST::makeNode(const std::string& key, const Song& song) {
    Node* node = new Node{key, song, nullptr, nullptr};  // a new leaf: no children yet
    ++liveNodes_;
    return node;
}

void FavoritesBST::freeNode(Node* node) {
    delete node;
    --liveNodes_;
}

std::size_t FavoritesBST::liveNodeCount() { return liveNodes_; }

// ============================================================================
// 2. RULE OF FIVE
// ============================================================================

// Destructor: runs automatically when a tree goes out of scope.
FavoritesBST::~FavoritesBST() {
    destroyTree(root_);
}

// Copy constructor: `FavoritesBST b(a);`
// copyTree() allocates brand-new nodes, so b and a share nothing.
FavoritesBST::FavoritesBST(const FavoritesBST& other)
    : root_(copyTree(other.root_)), size_(other.size_) {}

// Copy assignment: `b = a;`, using the "copy-and-swap" technique:
//   1. Make a full copy of `other` in a temporary tree.
//   2. Swap our contents with the temporary: we get the new nodes, and the
//      temporary gets our OLD nodes.
//   3. When `temp` goes out of scope at the closing brace, its destructor
//      frees our old nodes.
// Why do it this way? If copying fails partway (out of memory), the exception
// happens in step 1, before we've touched our own tree, so it's still intact.
// The `this != &other` check skips the work for `a = a;`.
FavoritesBST& FavoritesBST::operator=(const FavoritesBST& other) {
    if (this != &other) {
        FavoritesBST temp(other);  // if copying throws, *this is untouched
        std::swap(root_, temp.root_);
        std::swap(size_, temp.size_);
    }  // temp's destructor frees our old nodes
    return *this;
}

// Move constructor: `FavoritesBST b(std::move(a));`
// Instead of copying nodes, just take a's root pointer (O(1)). Then set a's
// root to nullptr so a's destructor won't free the nodes we now own.
FavoritesBST::FavoritesBST(FavoritesBST&& other) noexcept
    : root_(other.root_), size_(other.size_) {
    other.root_ = nullptr;
    other.size_ = 0;
}

// Move assignment: `b = std::move(a);`
// Free our current nodes first (otherwise they'd leak), then take a's nodes
// and leave a empty.
FavoritesBST& FavoritesBST::operator=(FavoritesBST&& other) noexcept {
    if (this != &other) {
        destroyTree(root_);
        root_ = other.root_;
        size_ = other.size_;
        other.root_ = nullptr;
        other.size_ = 0;
    }
    return *this;
}

// Deep-copies a subtree and returns the root of the copy. Pre-order: copy this
// node FIRST, so the copied children have a parent to attach to, then copy the
// left subtree, then the right subtree (recursively).
// If `new` throws partway through (out of memory), the try/catch frees the
// nodes copied so far before passing the exception on, so nothing leaks.
FavoritesBST::Node* FavoritesBST::copyTree(const Node* source) {
    if (source == nullptr) return nullptr;  // copy of an empty subtree is empty
    Node* copy = makeNode(source->key, source->song);
    try {
        copy->left = copyTree(source->left);
        copy->right = copyTree(source->right);
    } catch (...) {
        destroyTree(copy);
        throw;
    }
    return copy;
}

// Frees a whole subtree. Post-order: free the children FIRST, then the node.
// The order matters: once a node is deleted we can no longer read its
// left/right pointers, so its children must be dealt with before it.
void FavoritesBST::destroyTree(Node* node) {
    if (node == nullptr) return;
    destroyTree(node->left);
    destroyTree(node->right);
    freeNode(node);
}

void FavoritesBST::clear() {
    destroyTree(root_);
    root_ = nullptr;  // don't leave a pointer to freed memory behind
    size_ = 0;
}

// ============================================================================
// 3. INSERT AND SEARCH
// ============================================================================

// Walk down from the root. At each node go left if the new key is smaller,
// right if it's larger. When the side we want to go to is empty (nullptr),
// that's exactly where the new node belongs, because every comparison on the
// way down put it on the correct side of each ancestor.
// Example: inserting "kiwi" into the tree in FavoritesBST.h:
//   mango (kiwi < mango, go left) -> fig (kiwi > fig, go right) ->
//   honeydew (kiwi > honeydew, right is empty) -> becomes honeydew's right child.
bool FavoritesBST::insert(const Song& song) {
    const std::string key = loader::normalizeTitle(song.title);
    if (key.empty()) return false;  // a blank title can't be looked up later

    if (root_ == nullptr) {  // empty tree: the new node becomes the root
        root_ = makeNode(key, song);
        ++size_;
        return true;
    }

    Node* current = root_;
    while (true) {
        if (key < current->key) {
            if (current->left == nullptr) {  // free spot found
                current->left = makeNode(key, song);
                break;
            }
            current = current->left;  // keep going down the left side
        } else if (current->key < key) {
            if (current->right == nullptr) {  // free spot found
                current->right = makeNode(key, song);
                break;
            }
            current = current->right;  // keep going down the right side
        } else {
            return false;  // duplicate title
        }
    }
    ++size_;
    return true;
}

// Same walk as insert(), but it stops when the key matches, or when it falls
// off the bottom of the tree (nullptr), which means the key isn't there.
const FavoritesBST::Node* FavoritesBST::findNode(const std::string& key) const {
    const Node* current = root_;
    while (current != nullptr) {
        if (key < current->key) {
            current = current->left;
        } else if (current->key < key) {
            current = current->right;
        } else {
            return current;  // equal: found it
        }
    }
    return nullptr;
}

const Song* FavoritesBST::search(const std::string& title) const {
    // Normalize the user's text the same way keys were normalized on insert,
    // so "  PEACH " finds "Peach".
    const Node* node = findNode(loader::normalizeTitle(title));
    return node == nullptr ? nullptr : &node->song;
}

bool FavoritesBST::contains(const std::string& title) const {
    return search(title) != nullptr;
}

// ============================================================================
// 4. REMOVE
// ============================================================================

bool FavoritesBST::remove(const std::string& title) {
    if (!removeNode(root_, loader::normalizeTitle(title))) return false;
    --size_;  // only count it if something was actually removed
    return true;
}

// Recursively finds the node with `key` and removes it while keeping the BST
// rule true. `node` is a REFERENCE to the pointer that points at the current
// subtree (root_, or some parent's left/right field). Assigning a new value to
// `node` therefore relinks the parent directly; no separate "parent" variable
// is needed.
//
// Once the node is found there are three cases, based on how many children
// it has.
//
// CASE 0: no children (a leaf). Remove "honeydew":
/*
            fig                 fig
           /   \       ->      /
      cherry   honeydew     cherry
*/
//   Just delete it; the parent's pointer becomes nullptr.
//
// CASE 1: one child. Remove "cherry" (its only child is "apple"):
/*
            fig                 fig
           /           ->      /
      cherry                apple
        /
     apple
*/
//   The child moves up into the removed node's place. Everything under it was
//   already on the correct side of every ancestor, so the BST rule still holds.
//
// CASE 2: two children. Remove "mango":
/*
              mango                       peach
             /     \                     /     \
          fig       tangerine   ->    fig       tangerine
                   /
              peach
*/
//   We can't splice it out, because there would be two children to reattach.
//   Instead, replace mango's data with its IN-ORDER SUCCESSOR: the next title
//   alphabetically, which is the smallest node in the right subtree (go right
//   once, then left as far as possible). Here that's "peach". The successor is
//   larger than everything on the left and smaller than everything else on the
//   right, so it can take mango's place without breaking the BST rule. Then
//   delete the original peach node from the right subtree. It can't have a left
//   child (otherwise that child would be smaller and would be the successor),
//   so deleting it is always case 0 or case 1.
bool FavoritesBST::removeNode(Node*& node, const std::string& key) {
    if (node == nullptr) return false;  // fell off the tree: key not found
    if (key < node->key) return removeNode(node->left, key);   // search left
    if (node->key < key) return removeNode(node->right, key);  // search right

    // Found it.
    if (node->left == nullptr || node->right == nullptr) {
        // 0 children: child is nullptr, so the parent's pointer becomes null.
        // 1 child:    the only child moves up into this node's place.
        Node* child = (node->left != nullptr) ? node->left : node->right;
        freeNode(node);
        node = child;  // relinks the parent (or root_) to the child
        return true;
    }

    // 2 children: copy the in-order successor (the smallest key in the right
    // subtree) into this node, then delete the successor from the right
    // subtree. The successor has no left child, so that delete is case 0 or 1.
    const Node* successor = node->right;                               // one step right...
    while (successor->left != nullptr) successor = successor->left;    // ...then all the way left
    const std::string successorKey = successor->key;  // copy: the original node is about to be deleted
    node->key = successorKey;
    node->song = successor->song;
    return removeNode(node->right, successorKey);
}

// ============================================================================
// 5. TRAVERSAL AND INFO
// ============================================================================

// In-order traversal: left subtree, this node, right subtree.
// Because of the BST rule this visits the songs in A-Z order.
void FavoritesBST::collectInOrder(const Node* node, std::vector<Song>& out) {
    if (node == nullptr) return;
    collectInOrder(node->left, out);   // everything smaller first
    out.push_back(node->song);         // then this song
    collectInOrder(node->right, out);  // then everything larger
}

std::vector<Song> FavoritesBST::inOrder() const {
    std::vector<Song> out;
    out.reserve(size_);  // we know exactly how many songs are coming
    collectInOrder(root_, out);
    return out;
}

void FavoritesBST::printInOrder(std::ostream& out) const {
    out << "Favorites A-Z (" << size_ << ")\n";
    if (isEmpty()) {
        out << "  (no favorites yet)\n";
        return;
    }
    Catalog::printSongs(out, inOrder());  // same table layout as catalog browsing
}

// Height of a subtree = 1 (for this node) + the height of its taller child.
// An empty subtree has height 0.
int FavoritesBST::heightOf(const Node* node) {
    if (node == nullptr) return 0;
    return 1 + std::max(heightOf(node->left), heightOf(node->right));
}

std::size_t FavoritesBST::size() const { return size_; }

bool FavoritesBST::isEmpty() const { return size_ == 0; }

int FavoritesBST::height() const { return heightOf(root_); }
