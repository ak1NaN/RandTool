// Test the exported factory of the supplied macOS effect.
#include "../ControllerCases.hpp"
#ifndef RAND_APPKIT_CHECKS
int main(int argc,char**argv){
    assert(argc==2);
    auto* library=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!library){puts(dlerror());return 1;}
    auto make=reinterpret_cast<Factory>(dlsym(library,"CreatePlugInstance"));assert(make);
    verifyControllers(make);
    assert(dlclose(library)==0);
}
#endif
