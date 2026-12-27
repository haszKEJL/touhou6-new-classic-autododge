#pragma once
// Render synthetic test frames directly from the ImGui draw lists, without desktop capture.
#include <fstream>
inline void docshot(const char* name,ImGuiWindow* crop=nullptr) {
    auto data=ImGui::GetDrawData();
    int w=int(data->DisplaySize.x),h=int(data->DisplaySize.y);
    int l=crop?std::max(0,int(crop->Pos.x)-18):0,u=crop?std::max(0,int(crop->Pos.y)-18):0;
    int r=crop?std::min(w,int(crop->Pos.x+crop->Size.x)+18):w,b=crop?std::min(h,int(crop->Pos.y+crop->Size.y)+18):h;
    std::vector<unsigned char> img(w*h*3);
    for(int i=0;i<w*h;i++){img[i*3]=12;img[i*3+1]=15;img[i*3+2]=30;}
    int tw,th;unsigned char* tex;
    ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&tex,&tw,&th);
    for(auto list:data->CmdLists) for(auto& cmd:list->CmdBuffer) {
        auto box=cmd.ClipRect;
        for(unsigned j=0;j+2<cmd.ElemCount;j+=3) {
            auto vert=[&](int i){return list->VtxBuffer[cmd.VtxOffset+list->IdxBuffer[cmd.IdxOffset+j+i]];};
            auto a=vert(0),d=vert(1),e=vert(2);
            float x1=d.pos.x-a.pos.x,y1=d.pos.y-a.pos.y,x2=e.pos.x-a.pos.x,y2=e.pos.y-a.pos.y,det=x1*y2-x2*y1;
            if(std::abs(det)<.001f)continue;
            int minx=std::max({l,int(box.x),int(std::min({a.pos.x,d.pos.x,e.pos.x}))});
            int maxx=std::min({r,int(box.z),1+int(std::max({a.pos.x,d.pos.x,e.pos.x}))});
            int miny=std::max({u,int(box.y),int(std::min({a.pos.y,d.pos.y,e.pos.y}))});
            int maxy=std::min({b,int(box.w),1+int(std::max({a.pos.y,d.pos.y,e.pos.y}))});
            for(int y=miny;y<maxy;++y)for(int x=minx;x<maxx;++x) {
                float dx=x+.5f-a.pos.x,dy=y+.5f-a.pos.y,m=(dx*y2-dy*x2)/det,n=(dy*x1-dx*y1)/det,k=1-m-n;
                if(std::min({k,m,n})<-.00001f)continue;
                int tx=std::clamp(int((k*a.uv.x+m*d.uv.x+n*e.uv.x)*tw),0,tw-1),ty=std::clamp(int((k*a.uv.y+m*d.uv.y+n*e.uv.y)*th),0,th-1);
                auto color=[&](int ch){return k*((a.col>>ch)&255)+m*((d.col>>ch)&255)+n*((e.col>>ch)&255);};
                float alpha=color(24)*tex[4*(ty*tw+tx)+3]/65025.f;
                for(int c=0;c<3;c++){auto& p=img[3*(y*w+x)+c];p=(unsigned char)std::clamp(p*(1-alpha)+color(8*c)*alpha,0.f,255.f);}
            }
        }
    }
    std::ofstream file(name,std::ios::binary);
    file<<"P6\n"<<r-l<<" "<<b-u<<"\n255\n";
    for(int y=u;y<b;++y)file.write((char*)&img[(y*w+l)*3],(r-l)*3);
}
