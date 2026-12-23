// The Crypto library's random source is never used by the engine; this satisfies the linker.
#include <RNG.h>
RNGClass::RNGClass(){}RNGClass::~RNGClass(){}void RNGClass::rand(uint8_t* d,size_t n){while(n--)*d++=0;}RNGClass RNG;
