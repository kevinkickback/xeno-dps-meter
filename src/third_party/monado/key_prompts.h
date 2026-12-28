// SPDX-License-Identifier: GPL-3.0-or-later
// Monado Next 0.1.7 keyboard/mouse painter adapted to C++; see NOTICE.md.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cwctype>
#include <string_view>
#include <vector>
namespace monado_prompts {
struct Letter { wchar_t key; const char* path; };
constexpr Letter Letters[]{
    {L'A', "062046 1333"},
    {L'B', "06003041423303 03334445361606"},
    {L'C', "4130100105163645"},
    {L'D', "06003041453606"},
    {L'E', "40000646 0343"},
    {L'F', "400006 0343"},
    {L'G', "41301001051636454323"},
    {L'H', "0006 4046 0343"},
    {L'I', "0040 2026 0646"},
    {L'J', "0040 4045351505"},
    {L'K', "0006 400346"},
    {L'L', "000646"},
    {L'M', "0600224046"},
    {L'N', "06004640"},
    {L'O', "103041453616050110"},
    {L'P', "06003041423303"},
    {L'Q', "103041453616050110 2446"},
    {L'R', "06003041423303 2346"},
    {L'S', "413010010213334435260605"},
    {L'T', "0040 2026"},
    {L'U', "000515354540"},
    {L'V', "002640"},
    {L'W', "0016243640"},
    {L'X', "0046 4006"},
    {L'Y', "002340 2326"},
    {L'Z', "00400646"},
    {L'0', "103041453616050110"},
    {L'1', "012026 0646"},
    {L'2', "01103041420646"},
    {L'3', "0110304142334345361605"},
    {L'4', "300444 4046"},
    {L'5', "400003234445361605"},
    {L'6', "4130100105103645443303"},
    {L'7', "004016"},
    {L'8', "1030414233030210 033344453616050403"},
    {L'9', "433313020110304145361605"},
    {L'+', "0343 2125"},
    {L'-', "0343"},
    {L'.', "2626"},
    {L'/', "0640"},
    {L'?', "01103041422224 2626"},
};
struct Segment { double x0,y0,x1,y1; };
using Color = std::array<unsigned,4>;
inline bool Rounded(double x,double y,double w,double h,double r) {
    const auto dx=std::max(std::abs(x)-w+r,0.),dy=std::max(std::abs(y)-h+r,0.);
    return dx*dx+dy*dy<=r*r;
}
inline bool Stroke(double x,double y,const Segment& s,double width) {
    const auto vx=s.x1-s.x0,vy=s.y1-s.y0,dx=x-s.x0,dy=y-s.y0,length=vx*vx+vy*vy;
    const auto t=length ? std::clamp((dx*vx+dy*vy)/length,0.,1.) : 0.;
    return (dx-vx*t)*(dx-vx*t)+(dy-vy*t)*(dy-vy*t)<=width*width;
}
inline Color Shell(double x,double y,double w,double h,double r) {
    if (!Rounded(x,y,w,h,r)) return Rounded(x,y-.018,w+.026,h+.028,r+.025) ? Color{5,9,17,210} : Color{};
    if (!Rounded(x,y,w-.031,h-.031,r-.021)) return {119,211,238,255};
    const auto shade=unsigned(std::nearbyint(30-y*18));
    return {shade-8,shade-3,shade+7,255};
}
inline bool Arrow(double x,double y,int dx,int dy) {
    const auto forward=x*dx+y*dy,across=x*dy-y*dx;
    return forward>=-.15 && forward<=.17 && std::abs(across)<=(.20-forward)*.64;
}
inline std::vector<uint32_t> Paint(std::wstring_view label,int side=96) {
    if(label.empty() || side<=0 || side>256) return {};
    const double width=std::min(.415,.290+.022*(double(label.size())-1));
    const double textWidth=std::min(width*1.42,.65),textHeight=.30;
    const auto text=label.substr(0,6);
    const double scale=std::min(textHeight/6,textWidth/(text.size()*6.2-2.2));
    const double weight=std::max(.017,scale*.58);
    std::vector<Segment> segments;
    if (!label.starts_with(L"@")) for(size_t i=0;i<text.size();++i) {
        const char* path=Letters[std::size(Letters)-1].path;
        for (const auto& letter:Letters) if (letter.key==std::towupper(text[i])) { path=letter.path; break; }
        const double origin=(double(i)-(text.size()-1)/2.)*6.2-2;
        bool previous=false; double px=0,py=0;
        for(size_t j=0;path[j];) {
            if(path[j]==' ') { previous=false; ++j; continue; }
            const double x=(path[j]-'0'+origin)*scale,y=(path[j+1]-'0'-3)*scale;
            if(previous) segments.push_back({px,py,x,y});
            px=x;py=y;previous=true;j+=2;
        }
    }
    const auto sample=[&](double x,double y)->Color {
        if(label.starts_with(L"@mouse") || label.starts_with(L"@wheel")) {
            auto bg=Shell(x,y,.27,.403,.208);
            if(Rounded(x,y+.14,.196,.204,.15)) {
                if((label==L"@mouse1" && x<-.032) || (label==L"@mouse3" && x>.032)) return {119,211,238,255};
                if((label==L"@mouse2" || label.starts_with(L"@wheel")) && Rounded(x,y+.17,.043,.091,.035)) return {248,250,255,255};
                if(std::abs(x)<.017 || std::abs(y-.043)<.016) return {7,12,22,255};
            }
            if(label.starts_with(L"@wheel") && Arrow(x*2.1,(y-.17)*2.1,0,label==L"@wheelup"?-1:1)) return {119,211,238,255};
            return bg;
        }
        if(label==L"@up" || label==L"@down" || label==L"@left" || label==L"@right") {
            const int dx=label==L"@left"?-1:label==L"@right"?1:0,dy=label==L"@up"?-1:label==L"@down"?1:0;
            return Arrow(x,y,dx,dy)?Color{248,250,255,255}:Shell(x,y,.37,.32,.11);
        }
        if(std::abs(x)<=textWidth/2+.04 && std::abs(y)<=textHeight/2+.04)
            for(const auto& s:segments) if(Stroke(x,y,s,weight)) return {248,250,255,255};
        return Shell(x,y,width,.305,.095);
    };
    std::vector<uint32_t> pixels(side*side);
    for(int y=0;y<side;++y) for(int x=0;x<side;++x) {
        std::array<unsigned,4> sums{};
        for(const double dy:{.25,.75}) for(const double dx:{.25,.75}) {
            const auto p=sample((x+dx-side/2.)/side,(y+dy-side/2.)/side);
            sums[3]+=p[3]; for(int c=0;c<3;++c) sums[c]+=p[c]*p[3];
        }
        const unsigned alpha=unsigned(std::nearbyint(sums[3]/4.));
        uint32_t pixel=alpha<<24;
        if(sums[3]) for(unsigned c=0;c<3;++c)
            pixel|=(unsigned(std::nearbyint(double(sums[c])/sums[3]))*alpha/255)<<((2-c)*8);
        pixels[y*side+x]=pixel;
    }
    return pixels;
}
} // namespace monado_prompts
