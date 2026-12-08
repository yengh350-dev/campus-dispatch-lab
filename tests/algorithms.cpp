#include "../src/dispatch.hpp"
#include <cassert>
#include <random>

int main() {
    using namespace dispatch;
    Index tree;
    for (std::size_t i=0; i<1000; ++i) tree.insert("ID"+std::to_string(i+1000),i);
    assert(tree.height() <= 15);
    for (std::size_t i=0; i<1000; ++i) assert(*tree.find("ID"+std::to_string(i+1000)) == i);
    assert(!tree.find("absent"));
    std::mt19937 rng(20261208);
    for (int trial=0; trial<20; ++trial) {
        constexpr int n=10, inf=100000;
        std::ostringstream map;
        std::array<std::array<int,n>,n> dist{};
        for (int i=0; i<n; ++i) {
            map << "node N" << i << '\n';
            dist[i].fill(inf);
            dist[i][i]=0;
        }
        for (int i=0; i<n; ++i) for (int j=i+1; j<n; ++j) {
            if (rng()%3 != 0) continue;
            dist[i][j]=dist[j][i]=static_cast<int>(rng()%30)+1;
            map << "road N" << i << " N" << j << ' ' << dist[i][j] << '\n';
        }
        auto graph=Graph::read(map.str());
        for (int k=0; k<n; ++k) for (int i=0; i<n; ++i) for (int j=0; j<n; ++j)
            dist[i][j]=std::min(dist[i][j],dist[i][k]+dist[k][j]);
        for (int i=0; i<n; ++i) for (int j=0; j<n; ++j) {
            auto route=graph.shortest(i,j);
            assert(route.minutes == (dist[i][j]==inf ? -1 : dist[i][j]));
            if (route.minutes>=0) assert(route.path.front()==i && route.path.back()==j && graph.passable(route));
        }
    }
    std::vector<Order> orders{{"A",0,1,1,Status::waiting,{},{}},
                              {"B",0,1,3,Status::waiting,{},{}},
                              {"C",0,1,1,Status::waiting,{},{}}};
    std::vector<const Order*> rows{&orders[0],&orders[1],&orders[2]};
    merge_sort(rows,[](auto a,auto b){return a->priority>b->priority;});
    assert(rows[0]->id=="B" && rows[1]->id=="A" && rows[2]->id=="C");
}
