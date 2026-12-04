// Headless checks of the native editor and reader with real ImGui (no game):
//  roundtrip <file>  : each line (\n escaped) -> Serialize(Parse(x)), one per line
//  type <font> <ital>: a scripted session of typing / formatting through ImGui input; prints the markup
//  read <font> <ital>: a book through the reader with page turns; prints pages and the spread it ended on
#include "imgui.h"
#include "Editor.h"
#include "Reader.h"
#include <cstdio>
#include <fstream>
#include <string>
static std::string unesc(const std::string& x){std::string y;for(size_t i=0;i<x.size();++i){if(x[i]=='\\'&&i+1<x.size()&&x[i+1]=='n'){y+='\n';++i;}else y+=x[i];}return y;}
static std::string esc(const std::string& x){std::string y;for(char c:x){if(c=='\n')y+="\\n";else y+=c;}return y;}
int main(int argc,char**argv){
  std::string mode=argv[1];
  if(mode=="roundtrip"){std::ifstream f(argv[2]);std::string l;while(std::getline(f,l))printf("%s\n",esc(hq::editor::Serialize(hq::editor::Parse(unesc(l)))).c_str());return 0;}
  hq::book::SetEm(hq::book::EmFactorOf(argv[2]));
  ImGui::CreateContext();auto&io=ImGui::GetIO();io.DisplaySize={1600,1000};io.IniFilename=nullptr;
  ImFont*ui=io.Fonts->AddFontDefault();ImFont*r=io.Fonts->AddFontFromFileTTF(argv[2],30);ImFont*it=io.Fonts->AddFontFromFileTTF(argv[3],30);
  unsigned char*px;int w,h;io.Fonts->GetTexDataAsRGBA32(&px,&w,&h);io.Fonts->SetTexID((ImTextureID)1);
  hq::editor::Editor ed;hq::reader::View v;int frame=0;
  auto run=[&](auto fn){io.DeltaTime=1/60.f;ImGui::NewFrame();ImGui::SetNextWindowPos({0,0});ImGui::SetNextWindowSize({1500,950});ImGui::Begin("w");fn();ImGui::End();ImGui::Render();++frame;};
  if(mode=="type"){
    ed.Load("");
    auto draw=[&]{ed.Draw("m",800,{r,it,ui},40000);};
    run(draw);
    io.AddMousePosEvent(300,200);run(draw);io.AddMouseButtonEvent(0,true);run(draw);io.AddMouseButtonEvent(0,false);run(draw);
    auto type=[&](const char*s){for(const char*c=s;*c;++c)io.AddInputCharacter(*c);run(draw);};
    auto key=[&](ImGuiKey k,bool ctrl=false,bool shift=false){if(ctrl)io.AddKeyEvent(ImGuiMod_Ctrl,true);if(shift)io.AddKeyEvent(ImGuiMod_Shift,true);io.AddKeyEvent(k,true);run(draw);io.AddKeyEvent(k,false);if(ctrl)io.AddKeyEvent(ImGuiMod_Ctrl,false);if(shift)io.AddKeyEvent(ImGuiMod_Shift,false);run(draw);};
    type("Chapter One");                                // 1 heading line
    for(int i=0;i<11;i++)key(ImGuiKey_LeftArrow,false,true);   // select it
    printf("sel-heading\n");
    // Heading button: the first toolbar button; press via its position is fragile -> use Ctrl-less API: simulate click on toolbar
    io.AddMousePosEvent(40,30);run(draw);io.AddMouseButtonEvent(0,true);run(draw);io.AddMouseButtonEvent(0,false);run(draw);
    key(ImGuiKey_End);key(ImGuiKey_Enter);
    type("It was a ");key(ImGuiKey_B,true);type("dark");key(ImGuiKey_B,true);type(" and ");key(ImGuiKey_I,true);type("stormy");key(ImGuiKey_I,true);type(" night.");
    key(ImGuiKey_Enter);type("Second paragraph with a typo");key(ImGuiKey_Backspace);key(ImGuiKey_Backspace);type("o!");
    key(ImGuiKey_Z,true);                               // undo the last typing
    printf("%s\n",esc(ed.Text()).c_str());
    key(ImGuiKey_A,true);key(ImGuiKey_C,true);printf("clip:%s\n",esc(ImGui::GetClipboardText()?ImGui::GetClipboardText():"").c_str());
    printf("frames %d ok\n",frame);return 0;}
  if(mode=="shot"){   // one frame of the desk editor (sample loaded) beside the reader mid-turn, draw data to a JSON file
    std::string text;{std::ifstream f(argv[4]);std::string l;std::getline(f,l);text=unesc(l);}
    ed.Load(text);hq::reader::Set(v,"A Courier's Guide","Dragonborn",text,{r,it});
    auto draw=[&]{ImGui::BeginChild("ed",{560,900});ed.Draw("m",880,{r,it,ui},40000);ImGui::EndChild();ImGui::SameLine();ImGui::BeginChild("rd",{900,900});hq::reader::Draw(v,880,{r,it},true);ImGui::EndChild();};
    run(draw);run(draw);io.AddKeyEvent(ImGuiKey_RightArrow,true);run(draw);io.AddKeyEvent(ImGuiKey_RightArrow,false);
    for(int i=0;i<std::atoi(argv[5]);i++)run(draw);
    auto*dd=ImGui::GetDrawData();FILE*o=fopen(argv[6],"wb");
    fprintf(o,"{\"w\":%d,\"h\":%d,\"lists\":[",w,h);
    for(int n=0;n<dd->CmdListsCount;n++){auto*cl=dd->CmdLists[n];fprintf(o,"%s{\"v\":[",n?",":"");
      for(int i=0;i<cl->VtxBuffer.Size;i++){auto&q=cl->VtxBuffer[i];fprintf(o,"%s%.1f,%.1f,%.5f,%.5f,%u",i?",":"",q.pos.x,q.pos.y,q.uv.x,q.uv.y,q.col);}
      fprintf(o,"],\"i\":[");for(int i=0;i<cl->IdxBuffer.Size;i++)fprintf(o,"%s%u",i?",":"",cl->IdxBuffer[i]);
      fprintf(o,"],\"c\":[");for(int i=0;i<cl->CmdBuffer.Size;i++){auto&c=cl->CmdBuffer[i];fprintf(o,"%s[%.0f,%.0f,%.0f,%.0f,%u,%u]",i?",":"",c.ClipRect.x,c.ClipRect.y,c.ClipRect.z,c.ClipRect.w,c.ElemCount,c.IdxOffset);}
      fprintf(o,"]}");}
    fprintf(o,"]}");fclose(o);
    FILE*a=fopen((std::string(argv[6])+".rgba").c_str(),"wb");fwrite(px,1,(size_t)w*h*4,a);fclose(a);return 0;}
  if(mode=="read"){
    std::string text;{std::ifstream f(argv[4]);std::string l;std::getline(f,l);text=unesc(l);}
    hq::reader::Set(v,"A Courier's Guide","Dragonborn",text,{r,it});
    printf("pages %zu\n",v.pages.size());
    auto draw=[&]{hq::reader::Draw(v,1400,{r,it},true);};
    for(int t=0;t<3;t++){io.AddKeyEvent(ImGuiKey_RightArrow,true);run(draw);io.AddKeyEvent(ImGuiKey_RightArrow,false);for(int i=0;i<60;i++)run(draw);printf("after turn %d: left page %d (turning %d)\n",t+1,v.i,v.to);}
    io.AddKeyEvent(ImGuiKey_LeftArrow,true);run(draw);io.AddKeyEvent(ImGuiKey_LeftArrow,false);for(int i=0;i<20;i++)run(draw);
    printf("mid-turn back: left %d to %d, vertices %d\n",v.i,v.to,ImGui::GetDrawData()->TotalVtxCount);
    for(int i=0;i<60;i++)run(draw);printf("after back: left page %d\n",v.i);return 0;}
}
