#pragma once

#include <cstdint>
#include <cstddef>
#include <functional>
#include <utility>
#include <cassert>

template <typename Key, typename Value, typename Compare = std::less<Key>>
class RedBlackTree {
private:
    enum class Color : bool {
        Red,
        Black
    };

    struct Node {
        Key key;
        Value value;

        Node* parent = nullptr;
        Node* left = nullptr;
        Node* right = nullptr;

        Color color = Color::Red;

        template <typename K, typename V>
        Node(K&& k, V&& v)
            : key(std::forward<K>(k)),
              value(std::forward<V>(v)) {}
    };

public:
    RedBlackTree() = default;

    ~RedBlackTree() {
        clear();
    }

    RedBlackTree(const RedBlackTree&) = delete;
    RedBlackTree& operator=(const RedBlackTree&) = delete;

public:
    bool empty() const {
        return size_ == 0;
    }

    std::size_t size() const {
        return size_;
    }

    void clear() {
        destroy(root_);
        root_ = nullptr;
        size_ = 0;
    }

public:
    /**
     * 插入 key-value。
     *
     * 如果 key 不存在，插入新节点，返回 true。
     * 如果 key 已存在，覆盖旧 value，返回 false。
     *
     * 定时器场景中，如果可能出现相同过期时间，
     * 建议把 Key 设计成 {expire_ms, seq}，避免覆盖。
     */
    template <typename K, typename V>
    bool insert(K&& key, V&& value) {
        Node* parent = nullptr;
        Node* cur = root_;

        while (cur) {
            parent = cur;

            if (less(key, cur->key)) {
                cur = cur->left;
            } else if (less(cur->key, key)) {
                cur = cur->right;
            } else {
                cur->value = std::forward<V>(value);
                return false;
            }
        }

        Node* node = new Node(std::forward<K>(key), std::forward<V>(value));
        node->parent = parent;

        if (!parent) {
            root_ = node;
        } else if (less(node->key, parent->key)) {
            parent->left = node;
        } else {
            parent->right = node;
        }

        ++size_;
        rebalance_after_insert(node);
        return true;
    }

    /**
     * 删除指定 key。
     *
     * 返回 true 表示成功删除。
     * 返回 false 表示 key 不存在。
     */
    bool erase(const Key& key) {
        Node* node = find_node(key);
        if (!node) return false;

        erase_node(node);
        --size_;
        return true;
    }

    /**
     * 查找 key 对应的 value。
     *
     * 找到返回 value 指针。
     * 找不到返回 nullptr。
     *
     * 注意：返回的是树内部 value 的地址。
     * 后续 insert / erase 可能导致该指针失效。
     */
    Value* find(const Key& key) {
        Node* node = find_node(key);
        return node ? &node->value : nullptr;
    }

    const Value* find(const Key& key) const {
        Node* node = find_node(key);
        return node ? &node->value : nullptr;
    }

    bool contains(const Key& key) const {
        return find_node(key) != nullptr;
    }

    /**
     * 找第一个 key >= target 的 value。
     *
     * 定时器里一般用不到，但做范围查询时有用。
     */
    Value* lower_bound(const Key& target) {
        Node* node = lower_bound_node(target);
        return node ? &node->value : nullptr;
    }

    const Value* lower_bound(const Key& target) const {
        Node* node = lower_bound_node(target);
        return node ? &node->value : nullptr;
    }

    /**
     * 返回最小 key。
     *
     * 定时器里就是最近一次过期时间。
     */
    const Key* min_key() const {
        Node* node = minimum(root_);
        return node ? &node->key : nullptr;
    }

    Value* min_value() {
        Node* node = minimum(root_);
        return node ? &node->value : nullptr;
    }

    const Value* min_value() const {
        Node* node = minimum(root_);
        return node ? &node->value : nullptr;
    }

    /**
     * 删除并取出最小 key-value。
     *
     * 定时器最常用函数：
     * 每次检查 min_key() 是否到期，
     * 到期就 pop_min() 取出执行。
     */
    bool pop_min(Key& out_key, Value& out_value) {
        Node* node = minimum(root_);
        if (!node) return false;

        out_key = node->key;
        out_value = std::move(node->value);

        erase_node(node);
        --size_;
        return true;
    }

private:
    bool less(const Key& a, const Key& b) const {
        return comp_(a, b);
    }

    template <typename K>
    bool less(const K& a, const Key& b) const {
        return comp_(a, b);
    }

    static bool is_red(Node* node) {
        return node && node->color == Color::Red;
    }

    static bool is_black(Node* node) {
        return !node || node->color == Color::Black;
    }

private:
    Node* find_node(const Key& key) const {
        Node* cur = root_;

        while (cur) {
            if (less(key, cur->key)) {
                cur = cur->left;
            } else if (less(cur->key, key)) {
                cur = cur->right;
            } else {
                return cur;
            }
        }

        return nullptr;
    }

    Node* lower_bound_node(const Key& key) const {
        Node* cur = root_;
        Node* ans = nullptr;

        while (cur) {
            if (!less(cur->key, key)) {
                ans = cur;
                cur = cur->left;
            } else {
                cur = cur->right;
            }
        }

        return ans;
    }

    static Node* minimum(Node* node) {
        while (node && node->left) {
            node = node->left;
        }
        return node;
    }

private:
    /**
     * 左旋。
     *
     *      x                y
     *       \              /
     *        y     =>     x
     *       /              \
     *      b                b
     */
    void rotate_left(Node* x) {
        Node* y = x->right;
        assert(y);

        x->right = y->left;
        if (y->left) {
            y->left->parent = x;
        }

        y->parent = x->parent;

        if (!x->parent) {
            root_ = y;
        } else if (x == x->parent->left) {
            x->parent->left = y;
        } else {
            x->parent->right = y;
        }

        y->left = x;
        x->parent = y;
    }

    /**
     * 右旋。
     *
     *        x            y
     *       /              \
     *      y       =>       x
     *       \              /
     *        b            b
     */
    void rotate_right(Node* x) {
        Node* y = x->left;
        assert(y);

        x->left = y->right;
        if (y->right) {
            y->right->parent = x;
        }

        y->parent = x->parent;

        if (!x->parent) {
            root_ = y;
        } else if (x == x->parent->left) {
            x->parent->left = y;
        } else {
            x->parent->right = y;
        }

        y->right = x;
        x->parent = y;
    }

private:
    /**
     * 插入修复。
     *
     * 新插入节点默认是红色。
     * 插入只可能破坏一个性质：
     *
     *     红色节点不能有红色父亲。
     *
     * 修复分两类：
     *
     * 1. 叔叔是红色：
     *    父亲和叔叔染黑，祖父染红，问题向上冒。
     *
     * 2. 叔叔是黑色：
     *    通过旋转把局部结构修正，再重新染色。
     */
    void rebalance_after_insert(Node* node) {
        while (node != root_ && is_red(node->parent)) {
            Node* parent = node->parent;
            Node* grand = parent->parent;

            if (parent == grand->left) {
                Node* uncle = grand->right;

                if (is_red(uncle)) {
                    parent->color = Color::Black;
                    uncle->color = Color::Black;
                    grand->color = Color::Red;
                    node = grand;
                } else {
                    if (node == parent->right) {
                        node = parent;
                        rotate_left(node);
                        parent = node->parent;
                        grand = parent->parent;
                    }

                    parent->color = Color::Black;
                    grand->color = Color::Red;
                    rotate_right(grand);
                }
            } else {
                Node* uncle = grand->left;

                if (is_red(uncle)) {
                    parent->color = Color::Black;
                    uncle->color = Color::Black;
                    grand->color = Color::Red;
                    node = grand;
                } else {
                    if (node == parent->left) {
                        node = parent;
                        rotate_right(node);
                        parent = node->parent;
                        grand = parent->parent;
                    }

                    parent->color = Color::Black;
                    grand->color = Color::Red;
                    rotate_left(grand);
                }
            }
        }

        root_->color = Color::Black;
    }

private:
    /**
     * 用 replacement 替换 node 在父节点中的位置。
     *
     * 只负责父子指针。
     * 不负责颜色。
     * 不负责删除 node。
     * 不负责移动 node 的左右子树。
     */
    void replace_node(Node* node, Node* replacement) {
        if (!node->parent) {
            root_ = replacement;
        } else if (node == node->parent->left) {
            node->parent->left = replacement;
        } else {
            node->parent->right = replacement;
        }

        if (replacement) {
            replacement->parent = node->parent;
        }
    }

    /**
     * 删除一个确定存在的节点。
     *
     * 如果 node 有两个孩子：
     *   找 node 的后继 successor；
     *   用 successor 替代 node；
     *   实际被删除的位置变成 successor 原来的位置。
     *
     * 如果实际删除的是黑色节点，
     * 某些路径会少一层黑色，需要进入删除修复。
     */
    void erase_node(Node* node) {
        Node* removed = node;
        Color removed_original_color = removed->color;

        Node* replacement = nullptr;
        Node* replacement_parent = nullptr;

        if (!node->left) {
            replacement = node->right;
            replacement_parent = node->parent;

            replace_node(node, node->right);
        } else if (!node->right) {
            replacement = node->left;
            replacement_parent = node->parent;

            replace_node(node, node->left);
        } else {
            removed = minimum(node->right);
            removed_original_color = removed->color;

            replacement = removed->right;

            if (removed->parent == node) {
                replacement_parent = removed;
                if (replacement) {
                    replacement->parent = removed;
                }
            } else {
                replacement_parent = removed->parent;

                replace_node(removed, removed->right);

                removed->right = node->right;
                removed->right->parent = removed;
            }

            replace_node(node, removed);

            removed->left = node->left;
            removed->left->parent = removed;
            removed->color = node->color;
        }

        delete node;

        if (removed_original_color == Color::Black) {
            rebalance_after_erase(replacement, replacement_parent);
        }

        if (root_) {
            root_->color = Color::Black;
        }
    }

    /**
     * 删除修复。
     *
     * replacement 是替代被删除位置的节点，可能是 nullptr。
     * replacement_parent 是 replacement 的父节点。
     *
     * 为什么要额外传 parent？
     * 因为 nullptr 被当作黑色 NIL 节点，但 nullptr 本身没有 parent。
     *
     * 删除黑色节点后，replacement 所在路径会少一层黑色。
     * 可以理解为 replacement 带着一层 double black。
     */
    void rebalance_after_erase(Node* node, Node* parent) {
        while (node != root_ && is_black(node)) {
            if (!parent) break;

            bool node_is_left = (node == parent->left);
            Node* sibling = node_is_left ? parent->right : parent->left;

            if (!sibling) {
                node = parent;
                parent = node->parent;
                continue;
            }

            /**
             * Case 1：兄弟是红色。
             *
             * 兄弟红色时，父亲一定是黑色。
             * 先旋转，让兄弟变成新的局部根。
             * 然后转化成“兄弟是黑色”的情况继续处理。
             */
            if (is_red(sibling)) {
                sibling->color = Color::Black;
                parent->color = Color::Red;

                if (node_is_left) {
                    rotate_left(parent);
                    sibling = parent->right;
                } else {
                    rotate_right(parent);
                    sibling = parent->left;
                }
            }

            /**
             * 到这里，兄弟 sibling 一定是黑色。
             */

            Node* sibling_left = sibling->left;
            Node* sibling_right = sibling->right;

            /**
             * Case 2：兄弟是黑色，且兄弟的两个孩子都是黑色。
             *
             * sibling 染红，相当于 sibling 那边少一层黑色，
             * 用来补 node 这边缺失的黑色。
             *
             * 如果 parent 是红色，把 parent 染黑即可结束。
             * 如果 parent 是黑色，double black 继续向上冒。
             */
            if (is_black(sibling_left) && is_black(sibling_right)) {
                sibling->color = Color::Red;

                if (is_red(parent)) {
                    parent->color = Color::Black;
                    break;
                }

                node = parent;
                parent = node->parent;
                continue;
            }

            /**
             * Case 3 / Case 4：
             *
             * 兄弟是黑色，且兄弟至少有一个红孩子。
             * 通过一次或两次旋转解决 double black。
             */
            if (node_is_left) {
                /**
                 * node 在左，sibling 在右。
                 *
                 * 目标是让 sibling 的右孩子是红色，
                 * 然后对 parent 左旋。
                 */
                if (is_black(sibling_right)) {
                    if (sibling_left) {
                        sibling_left->color = Color::Black;
                    }

                    sibling->color = Color::Red;
                    rotate_right(sibling);

                    sibling = parent->right;
                    sibling_right = sibling->right;
                }

                sibling->color = parent->color;
                parent->color = Color::Black;

                if (sibling_right) {
                    sibling_right->color = Color::Black;
                }

                rotate_left(parent);
                node = root_;
                break;
            } else {
                /**
                 * node 在右，sibling 在左。
                 *
                 * 目标是让 sibling 的左孩子是红色，
                 * 然后对 parent 右旋。
                 */
                if (is_black(sibling_left)) {
                    if (sibling_right) {
                        sibling_right->color = Color::Black;
                    }

                    sibling->color = Color::Red;
                    rotate_left(sibling);

                    sibling = parent->left;
                    sibling_left = sibling->left;
                }

                sibling->color = parent->color;
                parent->color = Color::Black;

                if (sibling_left) {
                    sibling_left->color = Color::Black;
                }

                rotate_right(parent);
                node = root_;
                break;
            }
        }

        if (node) {
            node->color = Color::Black;
        }
    }

private:
    void destroy(Node* node) {
        if (!node) return;

        destroy(node->left);
        destroy(node->right);

        delete node;
    }

private:
    Node* root_ = nullptr;
    std::size_t size_ = 0;
    Compare comp_{};
};