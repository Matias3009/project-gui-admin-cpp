// demo.cpp -- a program that USES libmochi through its C++ header.
//
// The very same source is linked twice by the Makefile:
//   bin/demo-static   g++ demo.o lib/libmochi.a          (code copied in)
//   bin/demo-shared   g++ demo.o -Llib -lmochi           (needs the .so at run time)
// Compare them with `make inspect`.
//
// usage: demo [happy|sleepy|surprised|love] [--no-color]
#include <mochi/mochi.hpp>

#include <cstring>
#include <iostream>

int main(int argc, char* argv[])
{
    mochi::Mood mood = mochi::Mood::happy;
    bool color = true;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--no-color") == 0)
            color = false;
        else if (!mochi::parse_mood(argv[i], mood)) {
            std::cerr << "unknown mood '" << argv[i]
                      << "' (happy, sleepy, surprised, love)\n";
            return 1;
        }
    }
    mochi::draw(std::cout, mood, color);
    std::cout << "libmochi " << mochi::version() << '\n';
    return 0;
}
