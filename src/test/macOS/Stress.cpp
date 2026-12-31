// Offline stress run against the compiled effect. Only callbacks are timed.
// No audio, graphics or live-host scheduling is included in these timings.
#define RAND_APPKIT_CHECKS 1
#include "Checks.cpp"
#include "../StressCases.hpp"
#include "../engine/ScopeChecks.hpp"
int main(int argc,char** argv){
    assert(argc==2);
    auto* lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);assert(lib);
    auto make=reinterpret_cast<Factory>(dlsym(lib,"CreatePlugInstance"));assert(make);
    history();fixedWindowChecks();slowdownHistory();changingHistory();
    many(make);manyRepeat(make);competing(make);assert(dlclose(lib)==0);
}
