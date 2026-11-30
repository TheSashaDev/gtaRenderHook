#include <samm/samm_db_io.hpp>
#include <iostream>
#include <vector>
int main(int argc,char** argv){ if(argc!=2)return 2; try { samm::Skeleton s; std::vector<samm::Clip> c; saanim::Reader(argv[1]).Load(s,c); return 1; } catch(const std::exception&) { return 0; } }
