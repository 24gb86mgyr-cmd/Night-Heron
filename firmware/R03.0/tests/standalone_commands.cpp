#include "../src/CommandDictionary.h"
#include <cassert>
#include <cstring>
#include <cstdio>
static void expands(const char* raw,const char* expected){
 char b[128];snprintf(b,sizeof b,"%s",raw);
 assert(NH::expand(b,sizeof b));assert(!strcmp(b,expected));
}
int main(){
 expands("dIcT","DICT");expands("aLiAs","DICT");expands("aLs","DICT");
 expands("aLiAs WiFi","DICT WIFI");expands("alias list","ALIAS LIST");
 expands("alias set foo status","ALIAS SET FOO STATUS");
 expands("alias del foo","ALIAS DEL FOO");expands("d scan","DICT SCAN");
 puts("PASS standalone dictionary aliases and management commands");
}
