#pragma once

#include <string>
#include <vector>

// fusermount3 z pakietu fuse3: jedyna droga do montowania FUSE bez uprawnień administratora
int fusermount(const std::vector<std::string> &args, int comm);    // kod wyjścia; comm: gniazdo na otwarte /dev/fuse albo -1
int mountFuse(const std::string &path);                             // nieblokujące /dev/fuse albo -1
