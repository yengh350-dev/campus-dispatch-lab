#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dispatch {
using std::string;
using Words = std::vector<string>;

[[noreturn]] inline void fail(const string& message) { throw std::runtime_error(message); }

inline Words split(const string& line) {
    std::istringstream in(line);
    Words words;
    for (string word; in >> word;) words.push_back(std::move(word));
    return words;
}

inline bool label(const string& word) {
    return !word.empty() && word.size() <= 32 &&
        word.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == string::npos;
}

inline int number(const string& word, int limit) {
    if (word.empty() || word.size() > 9 || word.find_first_not_of("0123456789") != string::npos) fail("Invalid number: " + word);
    int result = std::stoi(word);
    if (result < 1 || result > limit) fail("Number out of range: " + word);
    return result;
}

class Index {
    struct Node {
        string key;
        std::size_t record;
        int height = 1;
        std::unique_ptr<Node> left, right;
        Node(string id, std::size_t position) : key(std::move(id)), record(position) {}
    };
    using Link = std::unique_ptr<Node>;
    Link root_;

    static int height(const Link& node) { return node ? node->height : 0; }
    static void update(Link& node) { node->height = 1 + std::max(height(node->left),height(node->right)); }
    static int balance(const Link& node) { return height(node->left)-height(node->right); }
    static void rotate_left(Link& node) {
        auto pivot = std::move(node->right);
        node->right = std::move(pivot->left);
        update(node);
        pivot->left = std::move(node);
        update(pivot);
        node = std::move(pivot);
    }
    static void rotate_right(Link& node) {
        auto pivot = std::move(node->left);
        node->left = std::move(pivot->right);
        update(node);
        pivot->right = std::move(node);
        update(pivot);
        node = std::move(pivot);
    }
    static void insert(Link& node, const string& key, std::size_t record) {
        if (!node) { node = std::make_unique<Node>(key,record); return; }
        if (key == node->key) fail("Duplicate order: " + key);
        if (key < node->key) insert(node->left,key,record);
        else insert(node->right,key,record);
        update(node);
        if (balance(node) > 1) {
            if (balance(node->left) < 0) rotate_left(node->left);
            rotate_right(node);
        } else if (balance(node) < -1) {
            if (balance(node->right) > 0) rotate_right(node->right);
            rotate_left(node);
        }
    }
public:
    void insert(const string& key, std::size_t record) { insert(root_,key,record); }
    const std::size_t* find(const string& key) const {
        for (auto node=root_.get(); node;) {
            if (key == node->key) return &node->record;
            node = key < node->key ? node->left.get() : node->right.get();
        }
        return nullptr;
    }
    int height() const { return height(root_); }
};

struct Route {
    int minutes = -1;
    std::vector<int> path;
};

class Graph {
    struct Edge { int to, minutes, road; };
    std::vector<std::vector<Edge>> edges_;
    std::map<string,int> ids_;
    std::vector<string> names_;
    std::map<std::pair<int,int>,int> roads_;
    std::vector<bool> closed_;

    static std::pair<int,int> pair(int a,int b) { return {std::min(a,b),std::max(a,b)}; }
public:
    static Graph read(const string& source) {
        Graph g;
        std::istringstream input(source);
        string line;
        while (std::getline(input,line)) {
            auto words = split(line);
            if (words.empty() || words[0].front() == '#') continue;
            if (words[0] == "node" && words.size() == 2 && label(words[1])) {
                if (g.names_.size() >= 10000) fail("Graph exceeds 10000 nodes.");
                if (!g.ids_.emplace(words[1],g.names_.size()).second) fail("Duplicate graph node.");
                g.names_.push_back(words[1]);
                g.edges_.emplace_back();
            } else if (words[0] == "road" && words.size() == 4) {
                int a=g.id(words[1]), b=g.id(words[2]), weight=number(words[3],10000);
                int index=static_cast<int>(g.closed_.size());
                if (a == b || !g.roads_.emplace(pair(a,b),index).second) fail("Repeated or looping road.");
                if (index >= 200000) fail("Graph exceeds 200000 roads.");
                g.edges_[a].push_back({b,weight,index});
                g.edges_[b].push_back({a,weight,index});
                g.closed_.push_back(false);
            } else fail("Invalid map record: " + line);
        }
        if (g.names_.empty()) fail("Map has no nodes.");
        return g;
    }
    int id(const string& name) const {
        auto i=ids_.find(name);
        if (i == ids_.end()) fail("Unknown campus node: " + name);
        return i->second;
    }
    const string& name(int id) const { return names_.at(id); }
    std::size_t nodes() const { return names_.size(); }
    std::size_t roads() const { return roads_.size(); }
    std::size_t closures() const { return std::count(closed_.begin(),closed_.end(),true); }
    void set_closed(int a,int b,bool blocked) {
        auto i=roads_.find(pair(a,b));
        if (i == roads_.end()) fail("Road does not exist.");
        if (closed_[i->second] == blocked) fail(blocked ? "Road is already closed." : "Road is already open.");
        closed_[i->second] = blocked;
    }
    bool passable(const Route& route) const {
        for (std::size_t i=1; i<route.path.size(); ++i)
            if (closed_[roads_.at(pair(route.path[i-1],route.path[i]))]) return false;
        return route.minutes >= 0;
    }
    Route shortest(int source,int target) const {
        constexpr int infinity=std::numeric_limits<int>::max();
        std::vector<int> distance(nodes(),infinity), parent(nodes(),-1);
        using Candidate=std::pair<int,int>;
        std::priority_queue<Candidate,std::vector<Candidate>,std::greater<Candidate>> heap;
        distance.at(source)=0;
        heap.push({0,source});
        while (!heap.empty()) {
            auto [minutes,here]=heap.top();
            heap.pop();
            if (minutes != distance[here]) continue;
            if (here == target) break;
            for (const auto& edge : edges_[here]) {
                if (closed_[edge.road] || minutes+edge.minutes >= distance[edge.to]) continue;
                distance[edge.to]=minutes+edge.minutes;
                parent[edge.to]=here;
                heap.push({distance[edge.to],edge.to});
            }
        }
        if (distance.at(target) == infinity) return {};
        Route route{distance[target],{}};
        for (int v=target; v!=-1; v=parent[v]) route.path.push_back(v);
        std::reverse(route.path.begin(),route.path.end());
        return route;
    }
    std::size_t reachable(int from) const {
        std::vector<bool> visited(nodes());
        std::queue<int> pending;
        pending.push(from);
        visited.at(from)=true;
        std::size_t count=0;
        while (!pending.empty()) {
            int current=pending.front();
            pending.pop();
            ++count;
            for (const auto& edge : edges_[current]) {
                if (closed_[edge.road] || visited[edge.to]) continue;
                visited[edge.to]=true;
                pending.push(edge.to);
            }
        }
        return count;
    }
};

enum class Status { waiting, assigned, delivered, cancelled };
inline const char* name(Status s) {
    return std::array{"waiting","assigned","delivered","cancelled"}.at(static_cast<std::size_t>(s));
}
struct Order {
    string id;
    int source, destination, priority;
    Status status=Status::waiting;
    string courier;
    Route route;
};

class Board {
    std::list<std::size_t> pending_[3];
    std::map<string,string> occupied_;
    Index index_;

    Order& lookup(const string& id) {
        const auto* position = index_.find(id);
        if (!position) fail("Order not found: " + id);
        return orders.at(*position);
    }
    static void demand(const Words& words,std::size_t n) {
        if (words.size() != n) fail("Incorrect number of arguments for " + words.front());
    }
public:
    Graph graph;
    std::vector<Order> orders;
    explicit Board(const Graph& map) : graph(map) {}

    const Order& find(const string& id) const {
        const auto* position = index_.find(id);
        if (!position) fail("Order not found: " + id);
        return orders.at(*position);
    }
    int tree_height() const { return index_.height(); }

    string apply(const Words& words) {
        const auto& command=words.at(0);
        if (command == "new") {
            demand(words,5);
            if (!label(words[1])) fail("Order ID must be 1–32 ASCII letters, digits, underscores or hyphens.");
            if (orders.size() >= 10000) fail("Order limit reached.");
            int from=graph.id(words[2]), to=graph.id(words[3]), p=number(words[4],3);
            if (from == to) fail("Pickup and destination must differ.");
            index_.insert(words[1],orders.size());
            pending_[p-1].push_back(orders.size());
            orders.push_back({words[1],from,to,p,Status::waiting,{},{}});
            return "Queued " + words[1];
        }
        if (command == "close" || command == "open") {
            demand(words,3);
            graph.set_closed(graph.id(words[1]),graph.id(words[2]),command == "close");
            return command == "close" ? "Road closed" : "Road reopened";
        }
        if (command == "dispatch") {
            demand(words,2);
            if (!label(words[1])) fail("Invalid courier ID.");
            if (occupied_.count(words[1])) fail("Courier already has an assigned order.");
            for (int priority=2; priority>=0; --priority) {
                auto& lane=pending_[priority];
                for (auto position=lane.begin(); position!=lane.end(); ++position) {
                    auto& order=orders[*position];
                    auto route=graph.shortest(order.source,order.destination);
                    if (route.minutes < 0) continue;
                    occupied_.emplace(words[1],order.id);
                    order.courier=words[1];
                    order.route=std::move(route);
                    order.status=Status::assigned;
                    lane.erase(position);
                    return "Assigned " + order.id + " to " + order.courier;
                }
            }
            fail("No reachable queued order.");
        }
        demand(words,2);
        auto& order=lookup(words[1]);
        if (command == "cancel") {
            if (order.status == Status::waiting) {
                pending_[order.priority-1].remove(*index_.find(order.id));
            } else if (order.status == Status::assigned) occupied_.erase(order.courier);
            else fail("Only waiting or assigned orders can be cancelled.");
            order.status=Status::cancelled;
            return "Cancelled " + order.id;
        }
        if (order.status != Status::assigned) fail("Order must be assigned.");
        if (command == "reroute") {
            auto route=graph.shortest(order.source,order.destination);
            if (route.minutes < 0) fail("Destination is unreachable.");
            order.route=std::move(route);
            return "Rerouted " + order.id;
        }
        if (command == "deliver") {
            if (!graph.passable(order.route)) fail("Assigned route is blocked. Reroute before delivery.");
            occupied_.erase(order.courier);
            order.status=Status::delivered;
            return "Delivered " + order.id;
        }
        fail("Unknown mutation: " + command);
    }
};

template<class Less>
inline void merge_sort(std::vector<const Order*>& rows, Less less) {
    std::vector<const Order*> buffer(rows.size());
    for (std::size_t run=1; run<rows.size(); run*=2) {
        for (std::size_t first=0; first<rows.size(); first+=2*run) {
            auto middle=std::min(first+run,rows.size()), end=std::min(first+2*run,rows.size());
            auto left=first, right=middle;
            for (auto out=first; out<end; ++out) {
                if (right == end || (left < middle && !less(rows[right],rows[left])))
                    buffer[out]=rows[left++];
                else buffer[out]=rows[right++];
            }
        }
        rows.swap(buffer);
    }
}
}
