/* ============================================================
 * 04 · 二叉搜索树（BST）示例
 *
 * 编译运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o 04_bst 04_bst.c
 *   ./04_bst
 *
 * 这里实现的是"不重复键"的二叉搜索树：
 *   左子树所有键 < 根键 < 右子树所有键
 *
 * 看完这个示例，你应该能回答：
 *   - 插入为什么用"指针的指针"可以不用递归？
 *   - 中序、前序、后序分别什么时候访问根？
 *   - 删除有两个孩子的节点，为什么要找后继？
 *   - 为什么按 1,2,3... 插入会让树退化成链表？
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct TreeNode {
    int key;
    struct TreeNode *left;
    struct TreeNode *right;
} TreeNode;

typedef struct {
    TreeNode *root;
    size_t size;
} BST;

void bst_init(BST *t)
{
    t->root = NULL;
    t->size = 0;
}

/* 后序释放：先释放左右子树，再释放自己。 */
static void free_node(TreeNode *n)
{
    if (!n) {
        return;
    }
    free_node(n->left);
    free_node(n->right);
    free(n);
}

void bst_free(BST *t)
{
    free_node(t->root);
    t->root = NULL;
    t->size = 0;
}

/* ------------------------------------------------------------
 * 插入：迭代 + 指针的指针。
 *
 * pp 指向"当前子树根指针"：
 *   一开始 pp = &t->root
 *   往左走：pp = &(*pp)->left
 *   往右走：pp = &(*pp)->right
 * 走到 *pp == NULL 时，*pp 就是新节点该待的位置。
 *
 * 返回值：0 成功，1 键已存在，-1 内存不足。
 * 分配失败时树结构完全不变。
 * ------------------------------------------------------------ */
int bst_insert(BST *t, int key)
{
    TreeNode **pp = &t->root;
    while (*pp) {
        if (key == (*pp)->key) {
            return 1;                 /* 不插入重复键 */
        }
        if (key < (*pp)->key) {
            pp = &(*pp)->left;
        } else {
            pp = &(*pp)->right;
        }
    }

    TreeNode *n = malloc(sizeof *n);
    if (!n) {
        return -1;
    }
    n->key = key;
    n->left = NULL;
    n->right = NULL;
    *pp = n;
    t->size++;
    return 0;
}

int bst_contains(const BST *t, int key)
{
    const TreeNode *p = t->root;
    while (p) {
        if (key == p->key) {
            return 1;
        }
        p = key < p->key ? p->left : p->right;
    }
    return 0;
}

size_t bst_size(const BST *t)
{
    return t->size;
}

/* ------------------------------------------------------------
 * 高度：空树 0，叶子 1。
 * 注意：这是"节点数"意义下的高度，不是边数。
 * ------------------------------------------------------------ */
static size_t height_node(const TreeNode *n)
{
    if (!n) {
        return 0;
    }
    size_t l = height_node(n->left);
    size_t r = height_node(n->right);
    return 1 + (l > r ? l : r);
}

size_t bst_height(const BST *t)
{
    return height_node(t->root);
}

/* ------------------------------------------------------------
 * 删除：递归返回"新的子树根"。
 *
 * 三种情况：
 *   1. 没有左孩子：用右孩子顶替；
 *   2. 没有右孩子：用左孩子顶替；
 *   3. 两个孩子都有：找右子树最小值（后继），复制键过来，
 *      再去右子树删掉那个后继节点。
 * ------------------------------------------------------------ */
static TreeNode *remove_node(TreeNode *node, int key, int *found)
{
    if (!node) {
        return NULL;
    }
    if (key < node->key) {
        node->left = remove_node(node->left, key, found);
    } else if (key > node->key) {
        node->right = remove_node(node->right, key, found);
    } else {
        *found = 1;
        if (!node->left) {
            TreeNode *r = node->right;
            free(node);
            return r;
        }
        if (!node->right) {
            TreeNode *l = node->left;
            free(node);
            return l;
        }

        /* 两个孩子：找右子树最小节点（中序后继） */
        TreeNode *succ = node->right;
        while (succ->left) {
            succ = succ->left;
        }
        node->key = succ->key;
        int dummy = 0;
        node->right = remove_node(node->right, succ->key, &dummy);
    }
    return node;
}

int bst_remove(BST *t, int key)
{
    int found = 0;
    t->root = remove_node(t->root, key, &found);
    if (found) {
        t->size--;
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------
 * 三种深度优先遍历：用 pos 记录"已经写了几个"。
 * 返回实际写入 out 的元素个数（最多 cap 个）。
 * ------------------------------------------------------------ */
static size_t inorder_node(const TreeNode *n, int *out, size_t cap, size_t pos)
{
    if (!n || pos >= cap) {
        return pos;
    }
    pos = inorder_node(n->left, out, cap, pos);
    if (pos < cap) {
        out[pos++] = n->key;
    }
    return inorder_node(n->right, out, cap, pos);
}

size_t bst_inorder(const BST *t, int *out, size_t cap)
{
    if (!out || cap == 0) {
        return 0;
    }
    return inorder_node(t->root, out, cap, 0);
}

static size_t preorder_node(const TreeNode *n, int *out, size_t cap, size_t pos)
{
    if (!n || pos >= cap) {
        return pos;
    }
    out[pos++] = n->key;
    pos = preorder_node(n->left, out, cap, pos);
    return preorder_node(n->right, out, cap, pos);
}

size_t bst_preorder(const BST *t, int *out, size_t cap)
{
    if (!out || cap == 0) {
        return 0;
    }
    return preorder_node(t->root, out, cap, 0);
}

static size_t postorder_node(const TreeNode *n, int *out, size_t cap, size_t pos)
{
    if (!n || pos >= cap) {
        return pos;
    }
    pos = postorder_node(n->left, out, cap, pos);
    pos = postorder_node(n->right, out, cap, pos);
    if (pos < cap) {
        out[pos++] = n->key;
    }
    return pos;
}

size_t bst_postorder(const BST *t, int *out, size_t cap)
{
    if (!out || cap == 0) {
        return 0;
    }
    return postorder_node(t->root, out, cap, 0);
}

/* ------------------------------------------------------------
 * 层序遍历：用一个 TreeNode* 数组当队列。
 * 队列长度最多是节点总数，所以一次 malloc 就够。
 * ------------------------------------------------------------ */
size_t bst_levelorder(const BST *t, int *out, size_t cap)
{
    if (!t->root || !out || cap == 0 || t->size == 0) {
        return 0;
    }
    if (t->size > SIZE_MAX / sizeof(TreeNode *)) {
        return 0;
    }
    TreeNode **q = malloc(t->size * sizeof *q);
    if (!q) {
        return 0;
    }

    size_t head = 0, tail = 0, written = 0;
    q[tail++] = t->root;
    while (head < tail && written < cap) {
        const TreeNode *n = q[head++];
        out[written++] = n->key;
        if (n->left) {
            q[tail++] = n->left;
        }
        if (n->right) {
            q[tail++] = n->right;
        }
    }
    free(q);
    return written;
}

/* ------------------------------------------------------------
 * 打印辅助：把树旋转 90° 打出来（右边在上）。
 * ------------------------------------------------------------ */
void bst_print_shape(const BST *t)
{
    /* 用显式栈太重；这里为了演示，递归打印。 */
    void print_node(const TreeNode *n, int depth);
    print_node(t->root, 0);
}

void print_node(const TreeNode *n, int depth)
{
    if (!n) {
        return;
    }
    print_node(n->right, depth + 1);
    for (int i = 0; i < depth; i++) {
        printf("    ");
    }
    printf("%d\n", n->key);
    print_node(n->left, depth + 1);
}

void print_array(const char *tag, const int *a, size_t n)
{
    printf("%-18s [", tag);
    for (size_t i = 0; i < n; i++) {
        printf("%s%d", i ? ", " : "", a[i]);
    }
    puts("]");
}

#ifndef DS_NO_MAIN
int main(void)
{
    BST t;
    bst_init(&t);

    puts("========== 1. 插入与树形 ==========");
    int keys[] = { 50, 30, 70, 20, 40, 60, 80, 35, 45, 65 };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        int rc = bst_insert(&t, keys[i]);
        printf("insert(%2d) = %d\n", keys[i], rc);
    }
    printf("size = %zu, height = %zu\n", bst_size(&t), bst_height(&t));
    puts("\n树形（逆时针旋转 90°：右边在上，左边在下）：");
    bst_print_shape(&t);

    puts("\n========== 2. 四种遍历 ==========");
    int buf[32];
    size_t n = bst_inorder(&t, buf, 32);
    print_array("中序（有序）", buf, n);
    n = bst_preorder(&t, buf, 32);
    print_array("前序", buf, n);
    n = bst_postorder(&t, buf, 32);
    print_array("后序", buf, n);
    n = bst_levelorder(&t, buf, 32);
    print_array("层序", buf, n);

    puts("\n规律：");
    puts("  中序  = 左 → 根 → 右，BST 的中序一定是升序；");
    puts("  前序  = 根 → 左 → 右，第一个是根；");
    puts("  后序  = 左 → 右 → 根，最后一个是根；");
    puts("  层序  = 一层一层，用队列实现。");

    puts("\n========== 3. 查找 ==========");
    int probes[] = { 50, 35, 80, 99, -1 };
    for (size_t i = 0; i < sizeof probes / sizeof probes[0]; i++) {
        printf("contains(%3d) = %d\n", probes[i], bst_contains(&t, probes[i]));
    }

    puts("\n========== 4. 重复插入 ==========");
    printf("insert(50) = %d（1 表示已存在，不插入）\n", bst_insert(&t, 50));
    printf("size 仍然是 %zu\n", bst_size(&t));

    puts("\n========== 5. 删除三种情况 ==========");
    puts("\n删除叶子 20：");
    printf("remove(20) = %d\n", bst_remove(&t, 20));
    bst_print_shape(&t);

    puts("\n删除只有一个孩子的 30（20 已删，30 剩下右孩子 40）：");
    printf("remove(30) = %d\n", bst_remove(&t, 30));
    bst_print_shape(&t);

    puts("\n删除有两个孩子的根 50（用右子树最小节点 60 顶替）：");
    printf("remove(50) = %d\n", bst_remove(&t, 50));
    bst_print_shape(&t);
    n = bst_inorder(&t, buf, 32);
    print_array("删除后中序", buf, n);

    puts("\n删除不存在的 999：");
    printf("remove(999) = %d（1 表示没找到）\n", bst_remove(&t, 999));
    printf("size 仍然是 %zu\n", bst_size(&t));

    puts("\n========== 6. 树的退化 ==========");
    BST bad;
    bst_init(&bad);
    for (int i = 1; i <= 10; i++) {
        bst_insert(&bad, i);
    }
    printf("按 1..10 顺序插入：size=%zu, height=%zu\n",
           bst_size(&bad), bst_height(&bad));
    puts("树退化成一条右斜链：");
    bst_print_shape(&bad);
    puts("此时查找 10 要走 10 步，复杂度从 O(log n) 退化成 O(n)。");
    bst_free(&bad);

    puts("\n========== 7. 释放 ==========");
    bst_free(&t);
    printf("free 后：root=%p size=%zu\n", (void *)t.root, t.size);
    return 0;
}
#endif /* DS_NO_MAIN */
