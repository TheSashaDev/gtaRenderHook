#include <samm/samm_db_io.hpp>
#include <iostream>
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    samm::Skeleton skeleton; std::vector<samm::Clip> clips;
    saanim::Reader(argv[1]).Load(skeleton, clips);
    if (!skeleton.Valid() || clips.empty() || clips.front().frames.empty()) return 3;
    std::cout << skeleton.Size() << " " << clips.front().frames.size() << "\n";
    return 0;
}
