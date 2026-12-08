#include "dispatch.hpp"
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <filesystem>
#include <iostream>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

using namespace dispatch;
namespace fs = std::filesystem;
constexpr std::size_t max_events = 10000;

bool mutation(const string& command) {
    static const std::array<string,7> commands{"new","close","open","dispatch","cancel","reroute","deliver"};
    return std::find(commands.begin(),commands.end(),command) != commands.end();
}

string read(const string& path) {
    std::ifstream input(path,std::ios::binary);
    if (!input) fail("Cannot read " + path);
    std::ostringstream out;
    out << input.rdbuf();
    if (input.bad() || out.bad()) fail("Cannot read " + path);
    return out.str();
}

std::uint64_t fingerprint(const string& bytes) {
    std::uint64_t result=14695981039346656037ULL;
    for (unsigned char byte : bytes) result=(result^byte)*1099511628211ULL;
    return result;
}

class Lock {
    int fd_;
public:
    explicit Lock(const string& path) : fd_(::open((path+".lock").c_str(),O_CREAT|O_RDWR|O_NOFOLLOW,0600)) {
        if (fd_ < 0) fail("Cannot open journal lock.");
        if (flock(fd_,LOCK_EX|LOCK_NB) != 0) { ::close(fd_); fail("Journal is already in use."); }
    }
    ~Lock() { ::close(fd_); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

struct History {
    std::vector<string> events, redo;
};

History load(const string& path,std::uint64_t signature) {
    if (!fs::exists(fs::symlink_status(path))) return {};
    if (!fs::is_regular_file(fs::symlink_status(path))) fail("Journal must be a regular file.");
    std::istringstream input(read(path));
    string line;
    if (!std::getline(input,line) || line != "CAMPUS-DISPATCH-1 " + std::to_string(signature))
        fail("Journal header does not match this map.");
    History history;
    bool redo=false;
    while (std::getline(input,line)) {
        if (!redo && line == "--REDO--") { redo=true; continue; }
        auto words=split(line);
        if (words.empty() || !mutation(words.front()) || line.size() > 180 ||
            history.events.size()+history.redo.size() >= max_events) fail("Invalid journal event.");
        (redo ? history.redo : history.events).push_back(line);
    }
    if (!redo) fail("Journal is missing its redo delimiter.");
    return history;
}

void save(const string& path,std::uint64_t signature,const History& history) {
    std::ostringstream content;
    content << "CAMPUS-DISPATCH-1 " << signature << '\n';
    for (const auto& event : history.events) content << event << '\n';
    content << "--REDO--\n";
    for (const auto& event : history.redo) content << event << '\n';
    string pattern = (fs::path(path).parent_path()/".dispatch-XXXXXX").string();
    std::vector<char> temp(pattern.begin(),pattern.end());
    temp.push_back(0);
    int fd=mkstemp(temp.data());
    if (fd<0) fail("Cannot create journal temp file.");
    auto bytes=content.str();
    std::size_t written=0;
    while (written<bytes.size()) {
        auto n=::write(fd,bytes.data()+written,bytes.size()-written);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        written+=static_cast<std::size_t>(n);
    }
    const bool flushed=written==bytes.size() && fsync(fd)==0;
    const int closed=::close(fd);
    if (!flushed || closed!=0 || std::rename(temp.data(),path.c_str())!=0) {
        std::remove(temp.data());
        fail("Cannot replace journal.");
    }
}

Board replay(const Graph& graph,const std::vector<string>& events) {
    Board board(graph);
    for (const auto& line : events) board.apply(split(line));
    return board;
}

void print_route(const Graph& graph,const Route& route) {
    if (route.minutes < 0) { std::cout << "unreachable"; return; }
    std::cout << route.minutes << " min  ";
    for (std::size_t i=0; i<route.path.size(); ++i) {
        if (i) std::cout << " -> ";
        std::cout << graph.name(route.path[i]);
    }
}

void print_order(const Board& board,const Order& order) {
    std::cout << order.id << "  P" << order.priority << "  " << name(order.status) << "  "
              << board.graph.name(order.source) << " -> " << board.graph.name(order.destination);
    if (!order.courier.empty()) {
        std::cout << "  [" << order.courier << "]  ";
        print_route(board.graph,order.route);
        if (order.status == Status::assigned && !board.graph.passable(order.route)) std::cout << "  BLOCKED";
    }
    std::cout << '\n';
}

constexpr auto help = "new ID PICKUP DROP PRIORITY  | dispatch COURIER  | find ID\n"
    "close A B  | open A B  | route A B  | reach NODE\n"
    "reroute ID  | deliver ID  | cancel ID  | list [priority|eta|id]\n"
    "summary  | history  | undo  | redo  | help  | quit\n";

void inspect(const Board& board,const History& history,const Words& words) {
    const auto& command=words[0];
    if (command == "help" && words.size() == 1) std::cout << help;
    else if (command == "find" && words.size() == 2) print_order(board,board.find(words[1]));
    else if (command == "route" && words.size() == 3) {
        print_route(board.graph,board.graph.shortest(board.graph.id(words[1]),board.graph.id(words[2])));
        std::cout << '\n';
    } else if (command == "reach" && words.size() == 2) {
        std::cout << "Reachable nodes: " << board.graph.reachable(board.graph.id(words[1])) << '/' << board.graph.nodes() << '\n';
    } else if (command == "history" && words.size() == 1) {
        for (std::size_t i=0; i<history.events.size(); ++i) std::cout << i+1 << "  " << history.events[i] << '\n';
        std::cout << "Redo available: " << history.redo.size() << '\n';
    } else if (command == "list" && words.size() <= 2) {
        string key=words.size() == 2 ? words[1] : "priority";
        if (key != "priority" && key != "eta" && key != "id") fail("List sort must be priority, eta or id.");
        std::vector<const Order*> rows;
        for (const auto& order : board.orders) rows.push_back(&order);
        auto eta=[](const Order* order) { return order->route.minutes < 0 ? std::numeric_limits<int>::max() : order->route.minutes; };
        merge_sort(rows,[&](const Order* a,const Order* b) {
            if (key == "id") return a->id < b->id;
            if (key == "eta") return eta(a) < eta(b);
            return a->priority > b->priority;
        });
        for (const auto* order : rows) print_order(board,*order);
        if (rows.empty()) std::cout << "No orders.\n";
    } else if (command == "summary" && words.size() == 1) {
        std::array<int,4> counts{};
        for (const auto& order : board.orders) ++counts.at(static_cast<std::size_t>(order.status));
        std::cout << "Waiting " << counts[0] << "  Assigned " << counts[1] << "  Delivered " << counts[2]
                  << "  Cancelled " << counts[3] << '\n'
                  << board.graph.nodes() << " nodes  " << board.graph.roads() << " roads  "
                  << board.graph.closures() << " closed  AVL height " << board.tree_height() << '\n';
    } else fail("Unknown command or incorrect arguments. See help.");
}

int main(int argc,char** argv) {
    try {
        if (argc == 2 && string(argv[1]) == "--help") {
            std::cout << "campus-dispatch [MAP [JOURNAL]]\n" << help;
            return 0;
        }
        if (argc > 3) fail("Usage: campus-dispatch [MAP [JOURNAL]]");
        string path=argc > 2 ? argv[2] : "dispatch.journal";
        auto source=read(argc > 1 ? argv[1] : "data/campus.map");
        auto signature=fingerprint(source);
        auto graph=Graph::read(source);
        Lock lock(path);
        auto history=load(path,signature);
        auto board=replay(graph,history.events);
        if (!history.redo.empty()) {
            auto trial=history.events;
            trial.insert(trial.end(),history.redo.rbegin(),history.redo.rend());
            replay(graph,trial);
        }
        std::cout << "CAMPUS DISPATCH  /  help lists commands\n";
        if (!history.events.empty()) std::cout << "Restored events: " << history.events.size() << '\n';
        string line;
        bool failed=false;
        while (std::getline(std::cin,line)) {
            auto words=split(line);
            if (words.empty() || words[0].front() == '#') continue;
            auto& cmd=words[0];
            if (cmd == "quit" && words.size() == 1) break;
            try {
                if (!mutation(cmd) && cmd != "undo" && cmd != "redo") { inspect(board,history,words); continue; }
                History next=history;
                string message;
                if (cmd == "undo" || cmd == "redo") {
                    if (words.size() != 1) fail("Unexpected arguments.");
                    auto& from=cmd == "undo" ? next.events : next.redo;
                    auto& to=cmd == "undo" ? next.redo : next.events;
                    if (from.empty()) fail("Nothing to " + cmd + ".");
                    message=cmd + " " + from.back();
                    to.push_back(std::move(from.back()));
                    from.pop_back();
                }
                auto candidate=replay(graph,next.events);
                if (mutation(cmd)) {
                    if (next.events.size() >= max_events) fail("Journal event limit reached.");
                    message=candidate.apply(words);
                    string canonical;
                    for (const auto& word : words) canonical += (canonical.empty() ? "" : " ") + word;
                    next.events.push_back(std::move(canonical));
                    next.redo.clear();
                }
                save(path,signature,next);
                history=std::move(next);
                board=std::move(candidate);
                std::cout << message << '\n';
            } catch (const std::exception& error) {
                failed=true;
                std::cerr << "ERROR " << error.what() << '\n';
            }
        }
        return failed ? 2 : 0;
    } catch (const std::exception& error) {
        std::cerr << "ERROR " << error.what() << '\n';
        return 1;
    }
}
