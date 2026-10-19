/* ============================================================
 * 07 · 图与遍历测试台
 *
 * 覆盖邻接表构建、BFS 距离、DFS 顺序、连通分量、随机对照。
 * 运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o /tmp/t07 tests/test_07_graph.c
 *   /tmp/t07
 * 含 ASan：
 *   bash tests/run_tests.sh 07
 * ============================================================ */
#define DS_NO_MAIN
#include "../examples/07_graph.c"

#include <stdio.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *what)
{
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n", what);
    }
}

static void check_dist(const int *got, const int *want, size_t n,
                       const char *what)
{
    for (size_t i = 0; i < n; i++) {
        if (got[i] != want[i]) {
            g_fail++;
            printf("  [失败] %s：dist[%zu] 期望 %d，实际 %d\n",
                   what, i, want[i], got[i]);
            return;
        }
    }
    g_pass++;
}

static void test_init_edges(void)
{
    puts("初始化 / 加边边界");
    Graph g;
    check(graph_init(&g, 0) == 0, "0 个顶点的图可以初始化");
    check(g.adj == NULL && g.n == 0 && g.edges == 0, "空图字段归零");
    check(graph_add_edge(&g, 0, 1) == -1, "空图加边失败");
    graph_free(&g);

    check(graph_init(&g, 4) == 0, "4 个顶点初始化成功");
    check(g.adj != NULL && g.n == 4 && g.edges == 0, "初始状态正确");
    check(graph_add_edge(&g, -1, 0) == -1, "负下标失败");
    check(graph_add_edge(&g, 0, 4) == -1, "越界下标失败");
    check(graph_add_edge(&g, 0, 1) == 0, "有向边 0->1 成功");
    check(g.edges == 1, "边数 = 1");
    check(g.adj[0] != NULL && g.adj[0]->to == 1, "0 的邻接表有 1");
    check(g.adj[1] == NULL, "有向图 1 的邻接表为空");

    check(graph_add_undirected(&g, 1, 2) == 0, "无向边 1-2 成功");
    check(g.edges == 3, "无向边算 2 条，总边数 3");
    check(g.adj[1] != NULL && g.adj[1]->to == 2, "1 的邻接表有 2");
    check(g.adj[2] != NULL && g.adj[2]->to == 1, "2 的邻接表有 1");

    graph_free(&g);
    check(g.adj == NULL && g.n == 0 && g.edges == 0, "free 后归零");
}

static void test_bfs_undirected(void)
{
    puts("无向图 BFS 距离 / 连通分量");
    Graph g;
    graph_init(&g, 8);
    int edges[][2] = {
        { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
        { 4, 5 }, { 5, 6 }
    };
    for (size_t i = 0; i < sizeof edges / sizeof edges[0]; i++) {
        graph_add_undirected(&g, edges[i][0], edges[i][1]);
    }

    int dist[8];
    size_t visited = graph_bfs(&g, 0, dist);
    check(visited == 4, "从 0 出发访问 4 个");
    int want0[] = { 0, 1, 2, 1, -1, -1, -1, -1 };
    check_dist(dist, want0, 8, "从 0 出发的距离");

    visited = graph_bfs(&g, 4, dist);
    check(visited == 3, "从 4 出发访问 3 个");
    int want4[] = { -1, -1, -1, -1, 0, 1, 2, -1 };
    check_dist(dist, want4, 8, "从 4 出发的距离");

    visited = graph_bfs(&g, 7, dist);
    check(visited == 1, "孤立点 7 只访问自己");
    check(dist[7] == 0, "dist[7] = 0");

    check(graph_components(&g) == 3, "连通分量 = 3");
    check(graph_bfs(&g, -1, dist) == 0, "非法 src 返回 0");
    check(graph_bfs(&g, 0, NULL) == 0, "dist=NULL 返回 0");

    graph_free(&g);
}

static void test_dfs(void)
{
    puts("DFS 顺序 / 截断");
    Graph g;
    graph_init(&g, 4);
    /* 星形：0 连 1,2,3。头插后 adj[0] 的顺序是 3,2,1 */
    graph_add_undirected(&g, 0, 1);
    graph_add_undirected(&g, 0, 2);
    graph_add_undirected(&g, 0, 3);

    int order[4];
    size_t n = graph_dfs(&g, 0, order, 4);
    check(n == 4, "DFS 访问 4 个");
    int want[] = { 0, 3, 2, 1 };
    for (int i = 0; i < 4; i++) {
        check(order[i] == want[i], "DFS 顺序由邻接表决定");
    }

    n = graph_dfs(&g, 0, order, 2);
    check(n == 2, "cap=2 只写 2 个");
    check(order[0] == 0 && order[1] == 3, "cap 截断的前缀正确");

    check(graph_dfs(&g, 0, NULL, 4) == 0, "order=NULL 返回 0");
    check(graph_dfs(&g, 0, order, 0) == 0, "cap=0 返回 0");
    check(graph_dfs(&g, 9, order, 4) == 0, "非法 src 返回 0");

    graph_free(&g);
}

static void test_directed_and_self_loop(void)
{
    puts("有向图 / 自环 / 重复边");
    Graph d;
    graph_init(&d, 6);
    graph_add_edge(&d, 0, 1);
    graph_add_edge(&d, 0, 2);
    graph_add_edge(&d, 1, 3);
    graph_add_edge(&d, 2, 3);
    graph_add_edge(&d, 3, 4);
    graph_add_edge(&d, 4, 5);

    int dist[6];
    size_t visited = graph_bfs(&d, 0, dist);
    check(visited == 6, "有向图从 0 能到全部 6 个");
    int want[] = { 0, 1, 1, 2, 3, 4 };
    check_dist(dist, want, 6, "有向图 BFS 距离");

    visited = graph_bfs(&d, 3, dist);
    check(visited == 3, "从 3 只能到 3,4,5");
    int want3[] = { -1, -1, -1, 0, 1, 2 };
    check_dist(dist, want3, 6, "从 3 出发的距离");

    Graph s;
    graph_init(&s, 2);
    graph_add_edge(&s, 0, 0);          /* 自环 */
    graph_add_edge(&s, 0, 1);
    graph_add_edge(&s, 0, 1);          /* 重复边 */
    visited = graph_bfs(&s, 0, dist);
    check(visited == 2, "自环 + 重复边不会导致重复访问");
    check(dist[0] == 0 && dist[1] == 1, "自环不影响距离");
    graph_free(&s);

    graph_free(&d);
}

static void test_chain(void)
{
    puts("长链");
    enum { N = 1000 };
    Graph g;
    graph_init(&g, N);
    for (int i = 0; i + 1 < N; i++) {
        graph_add_edge(&g, i, i + 1);
    }
    int *dist = malloc(N * sizeof *dist);
    if (!dist) {
        check(0, "malloc 失败");
        graph_free(&g);
        return;
    }
    size_t visited = graph_bfs(&g, 0, dist);
    check(visited == N, "链上从 0 能访问全部");
    check(dist[0] == 0 && dist[N - 1] == N - 1, "链尾距离是 N-1");

    int *order = malloc(N * sizeof *order);
    if (order) {
        size_t n = graph_dfs(&g, 0, order, N);
        check(n == N, "DFS 也能访问全部");
        check(order[0] == 0 && order[N - 1] == N - 1, "链上 DFS 顺序");
        free(order);
    }
    free(dist);
    graph_free(&g);
}

static void test_random_bfs(void)
{
    puts("随机图 BFS vs 邻接矩阵模型");
    enum { N = 64 };
    static int mat[N][N];
    memset(mat, 0, sizeof mat);

    Graph g;
    graph_init(&g, N);
    uint32_t seed = 0x27182818u;
    for (int i = 0; i < 500; i++) {
        seed = seed * 1664525u + 1013904223u;
        int u = (int)((seed >> 8) % N);
        seed = seed * 1664525u + 1013904223u;
        int v = (int)((seed >> 8) % N);
        if (graph_add_edge(&g, u, v) != 0) {
            check(0, "随机加边失败");
            break;
        }
        mat[u][v] = 1;
    }

    int dist[N], want[N], queue[N];
    for (int src = 0; src < N; src++) {
        /* 模型 BFS */
        for (int i = 0; i < N; i++) {
            want[i] = -1;
        }
        int head = 0, tail = 0;
        want[src] = 0;
        queue[tail++] = src;
        while (head < tail) {
            int u = queue[head++];
            for (int v = 0; v < N; v++) {
                if (mat[u][v] && want[v] == -1) {
                    want[v] = want[u] + 1;
                    queue[tail++] = v;
                }
            }
        }

        size_t visited = graph_bfs(&g, src, dist);
        size_t want_visited = 0;
        for (int i = 0; i < N; i++) {
            want_visited += (size_t)(want[i] != -1);
        }
        if (visited != want_visited) {
            g_fail++;
            printf("  [失败] src=%d 访问数不一致：期望 %zu，实际 %zu\n",
                   src, want_visited, visited);
            break;
        }
        if (memcmp(dist, want, sizeof dist) != 0) {
            g_fail++;
            printf("  [失败] src=%d 距离不一致\n", src);
            break;
        }
        if (src == N - 1) {
            g_pass++;
        }
    }

    graph_free(&g);
}

int main(void)
{
    puts("========== 图与遍历测试台 ==========");
    test_init_edges();
    test_bfs_undirected();
    test_dfs();
    test_directed_and_self_loop();
    test_chain();
    test_random_bfs();

    printf("\n__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
