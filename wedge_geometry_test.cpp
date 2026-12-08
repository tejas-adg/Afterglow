#include "wedge_geometry.h"
#include <array>
#include <numbers>

// Exercise silence, one peak, peaks across the seam and all peaks at maximum stretch.
static int check(ID2D1Factory* factory,float h,int active) {
    // Independently ask D2D whether adjacent filled outlines intersect, and probe
    // immediately inside/outside the parallel curve between the interpolation nodes.
    const float r=h*.26f*1.03f, rx=r*1.04f,ry=r*.96f, step=2*std::numbers::pi_v<float>/48;
    std::array<Microsoft::WRL::ComPtr<ID2D1PathGeometry>,48> paths;
    for(int i=0;i<48;++i){
        float axis=i*step-1.5707963f-.6f,v=(active==3 || (active>=1 && i==47) || (active==2 && i==0)) ? 1.f : 0.f;
        auto foot=[&](float off){return glow::rimEdge(rx,ry,axis,off);};
        paths[i]=glow::wedgeOutline(factory,h*(.008f+.16f*v*v),v,foot(-.4f*step),foot(0),foot(.4f*step));
        if(!paths[i]) return 2;
        for(int k=-39;k<=39;++k){
            auto q=foot(step*k*.01f);
            BOOL inside=FALSE,outside=TRUE;
            paths[i]->FillContainsPoint({q.x+.025f,q.y},nullptr,.001f,&inside);
            paths[i]->FillContainsPoint({q.x-.025f,q.y},nullptr,.001f,&outside);
            if(!inside || outside)return 8;
        }
    }
    auto rotation=D2D1::Matrix3x2F::Rotation(360.f/48);
    for(int i=0;i<48;++i){
        D2D1_GEOMETRY_RELATION relation{};
        if(FAILED(paths[i]->CompareWithGeometry(paths[(i+1)%48].Get(),&rotation,.001f,&relation)) ||
            relation!=D2D1_GEOMETRY_RELATION_DISJOINT)return 9;
    }
    return 0;
}

int main() {
    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()))) return 1;
    for(float height : {700.f,2160.f})
        for(int pattern=0;pattern<4;++pattern)
            if(int error=check(factory.Get(),height,pattern)) return error;
    return 0;
}
