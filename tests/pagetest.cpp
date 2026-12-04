#include "imgui.h"
#include "Book.h"
#include <cstdio>
#include <fstream>
#include <sstream>
int main(int argc,char**argv){
  hq::book::SetEm(hq::book::EmFactorOf(argv[1]));
  ImGui::CreateContext();auto&io=ImGui::GetIO();
  ImFont* r=io.Fonts->AddFontFromFileTTF(argv[1],30);ImFont* it=io.Fonts->AddFontFromFileTTF(argv[2],30);
  unsigned char*px;int w,h;io.Fonts->GetTexDataAsRGBA32(&px,&w,&h);
  std::ifstream f(argv[3]);std::string line;
  while(std::getline(f,line)){ // title \t author \t text (\n escaped as \\n)
    auto a=line.find('\t'),b=line.find('\t',a+1);std::string t=line.substr(0,a),au=line.substr(a+1,b-a-1),x=line.substr(b+1);
    std::string y;for(size_t i=0;i<x.size();++i){if(x[i]=='\\'&&i+1<x.size()&&x[i+1]=='n'){y+='\n';++i;}else y+=x[i];}
    printf("%d\n",hq::book::PagesOf(t,au,y,{r,it}));}
}
