/* ============================================================
 * 07 · 图与遍历示例（邻接表 + BFS/DFS）
 *
 * 编译运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o 07_graph 07_graph.c
 *   ./07_graph
 *
 * 图用"邻接表"存：
 *   一个顶点数组，每个顶点挂一条边链表。
 *   adj[0] -> 3 -> 2 -> NULL 表示 0 和 3、0 和 2 有边。
 *
 * 看完这个示例，你应该能回答：
 *   - 邻接表和邻接矩阵怎么选？
 *   - BFS 为什么用队列？DFS 为什么用栈/递归？
 *   - visited 标记不加会怎样？
 *   - 有向图和无向图的邻接表有什么区别？
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Edge {
    int to;
    struct Edge *next;
} Edge;

typedef struct {
    Edge **adj;          /* adj[i] 是顶点 i 的边链表头 */
    size_t n;            /* 顶点数 */
    size_t edges;        /* 有向边数；无向边算 2 条 */
} Graph;

/* ------------------------------------------------------------
 * 初始化：n 个顶点，邻接表全部置空。
 * n = 0 是合法的空图。
 * ------------------------------------------------------------ */
int graph_init(Graph *g, size_t n)
{
    g->adj = NULL;
    g->n = 0;
    g->edges = 0;
    if (n == 0) {
        return 0;
    }
    if (n > SIZE_MAX / sizeof *g->adj) {
        return -1;
    }
    Edge **adj = calloc(n, sizeof *adj);
    if (!adj) {
        return -1;
    }
    g->adj = adj;
    g->n = n;
    return 0;
}

void graph_free(Graph *g)
{
    if (!g || !g->adj) {
        return;
    }
    for (size_t i = 0; i < g->n; i++) {
        Edge *p = g->adj[i];
        while (p) {
            Edge *next = p->next;
            free(p);
            p = next;
        }
    }
    free(g->adj);
    g->adj = NULL;
    g->n = 0;
    g->edges = 0;
}

/* 有向边 u -> v。 */
int graph_add_edge(Graph *g, int u, int v)
{
    if (!g || !g->adj || u < 0 || v < 0 ||
        (size_t)u >= g->n || (size_t)v >= g->n) {
        return -1;
    }
    Edge *e = malloc(sizeof *e);
    if (!e) {
        return -1;
    }
    e->to = v;
    e->next = g->adj[u];
    g->adj[u] = e;
    g->edges++;
    return 0;
}

/* 无向边：两条有向边都要建。
 * 先把两个节点都分配好，再一起挂链，避免只加了一半。 */
int graph_add_undirected(Graph *g, int u, int v)
{
    if (!g || !g->adj || u < 0 || v < 0 ||
        (size_t)u >= g->n || (size_t)v >= g->n) {
        return -1;
    }
    Edge *a = malloc(sizeof *a);
    Edge *b = malloc(sizeof *b);
    if (!a || !b) {
        free(a);
        free(b);
        return -1;
    }
    a->to = v;
    b->to = u;

    a->next = g->adj[u];
    g->adj[u] = a;
    b->next = g->adj[v];
    g->adj[v] = b;
    g->edges += 2;
    return 0;
}

/* ------------------------------------------------------------
 * BFS：从 src 出发，按层扩展。
 *
 * dist 由调用者提供，长度至少 n；函数先全部置 -1。
 * 返回访问到的顶点数（包括 src）。
 *
 * 队列用 int 数组 + head/count 实现，和第 03 篇的环形队列
 * 是同一个思想；这里因为最多 n 个元素，用普通数组即可。
 * ------------------------------------------------------------ */
size_t graph_bfs(const Graph *g, int src, int *dist)
{
    if (!g || !g->adj || !dist || src < 0 || (size_t)src >= g->n) {
        return 0;
    }
    for (size_t i = 0; i < g->n; i++) {
        dist[i] = -1;
    }

    int *queue = malloc(g->n * sizeof *queue);
    if (!queue) {
        return 0;
    }
    size_t head = 0, tail = 0, visited = 0;

    dist[src] = 0;
    queue[tail++] = src;
    while (head < tail) {
        int u = queue[head++];
        visited++;
        for (const Edge *e = g->adj[u]; e; e = e->next) {
            if (dist[e->to] == -1) {
                dist[e->to] = dist[u] + 1;
                queue[tail++] = e->to;
            }
        }
    }
    free(queue);
    return visited;
}

/* ------------------------------------------------------------
 * DFS：递归前序。
 * order 由调用者提供，最多写 cap 个；返回实际写入数。
 *
 * visited 用字节数组；每次进入节点先标记，再递归它的邻居。
 * ------------------------------------------------------------ */
static size_t dfs_visit(const Graph *g, int u, unsigned char *visited,
                        int *order, size_t cap, size_t pos)
{
    if (pos >= cap) {
        return pos;
    }
    visited[u] = 1;
    order[pos++] = u;
    for (const Edge *e = g->adj[u]; e && pos < cap; e = e->next) {
        if (!visited[e->to]) {
            pos = dfs_visit(g, e->to, visited, order, cap, pos);
        }
    }
    return pos;
}

size_t graph_dfs(const Graph *g, int src, int *order, size_t cap)
{
    if (!g || !g->adj || !order || cap == 0 ||
        src < 0 || (size_t)src >= g->n) {
        return 0;
    }
    unsigned char *visited = calloc(g->n, 1);
    if (!visited) {
        return 0;
    }
    size_t n = dfs_visit(g, src, visited, order, cap, 0);
    free(visited);
    return n;
}

/* ------------------------------------------------------------
 * 连通分量个数（按无向图理解：有边就双向可达）。
 * 对每个未访问的顶点做一次 BFS，计数加一。
 * ------------------------------------------------------------ */
size_t graph_components(const Graph *g)
{
    if (!g || !g->adj || g->n == 0) {
        return 0;
    }
    unsigned char *visited = calloc(g->n, 1);
    int *queue = malloc(g->n * sizeof *queue);
    if (!visited || !queue) {
        free(visited);
        free(queue);
        return 0;
    }

    size_t components = 0;
    for (size_t s = 0; s < g->n; s++) {
        if (visited[s]) {
            continue;
        }
        components++;
        size_t head = 0, tail = 0;
        visited[s] = 1;
        queue[tail++] = (int)s;
        while (head < tail) {
            int u = queue[head++];
            for (const Edge *e = g->adj[u]; e; e = e->next) {
                if (!visited[e->to]) {
                    visited[e->to] = 1;
                    queue[tail++] = e->to;
                }
            }
        }
    }
    free(visited);
    free(queue);
    return components;
}

void graph_print(const char *tag, const Graph *g)
{
    printf("%s：%zu 个顶点，%zu 条有向边\n", tag, g->n, g->edges);
    for (size_t i = 0; i < g->n; i++) {
        printf("  %zu ->", i);
        for (const Edge *e = g->adj[i]; e; e = e->next) {
            printf(" %d", e->to);
        }
        putchar('\n');
    }
}

void print_dist(const int *dist, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (dist[i] == -1) {
            printf("  dist[%zu] = 不可达\n", i);
        } else {
            printf("  dist[%zu] = %d\n", i, dist[i]);
        }
    }
}

#ifndef DS_NO_MAIN
int main(void)
{
    puts("========== 1. 无向图：邻接表 ==========");
    Graph g;
    if (graph_init(&g, 8) != 0) {
        puts("初始化失败");
        return 1;
    }

    /* 两个连通分量：
     *   0-1-2-3 连成一份；4-5-6 连成另一份；7 孤立
     */
    int edges[][2] = {
        { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
        { 4, 5 }, { 5, 6 }
    };
    for (size_t i = 0; i < sizeof edges / sizeof edges[0]; i++) {
        graph_add_undirected(&g, edges[i][0], edges[i][1]);
    }
    graph_print("无向图", &g);
    puts("注意：邻接表是头插，所以每个顶点的邻居顺序和插入顺序相反。");

    puts("\n========== 2. BFS：按层扩展 ==========");
    int dist[8];
    size_t visited = graph_bfs(&g, 0, dist);
    printf("从 0 出发，访问了 %zu 个顶点\n", visited);
    print_dist(dist, 8);
    puts("dist 就是最短边数；BFS 第一次到达某个点时，走的一定是最短路。");

    puts("\n========== 3. DFS：一路走到底 ==========");
    int order[8];
    size_t n = graph_dfs(&g, 0, order, 8);
    printf("从 0 出发，DFS 前序：");
    for (size_t i = 0; i < n; i++) {
        printf("%s%d", i ? " -> " : "", order[i]);
    }
    putchar('\n');
    puts("DFS 的顺序取决于邻居链表的顺序；它不保证最短路。");

    puts("\n========== 4. 连通分量 ==========");
    printf("连通分量个数 = %zu（期望 3：{0,1,2,3}、{4,5,6}、{7}）\n",
           graph_components(&g));
    graph_free(&g);

    puts("\n========== 5. 有向图 ==========");
    Graph d;
    graph_init(&d, 6);
    graph_add_edge(&d, 0, 1);
    graph_add_edge(&d, 0, 2);
    graph_add_edge(&d, 1, 3);
    graph_add_edge(&d, 2, 3);
    graph_add_edge(&d, 3, 4);
    graph_add_edge(&d, 4, 5);
    graph_print("有向图", &d);

    int ddist[6];
    visited = graph_bfs(&d, 0, ddist);
    printf("从 0 出发，访问了 %zu 个顶点\n", visited);
    print_dist(ddist, 6);

    puts("\n有向图里 1 不一定能到 0：加边时只加了一个方向。");
    int back[6];
    visited = graph_bfs(&d, 3, back);
    printf("从 3 出发能访问 %zu 个顶点（到不了 0、1、2）\n", visited);
    graph_free(&d);

    return 0;
}
#endif /* DS_NO_MAIN */
