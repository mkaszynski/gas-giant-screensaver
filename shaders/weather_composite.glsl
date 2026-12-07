// Fused native compositor. Quantize exactly at the original
// RGBA16F boundary before applying the original display composition.
#include "display_color.glsl"
vec4 weatherHalf(vec4 value){
 uint rg=packHalf2x16(value.rg),ba=packHalf2x16(value.ba);
#ifdef OBSERVATORY_HALF_TRUNCATE
 vec2 roundedRG=unpackHalf2x16(rg),roundedBA=unpackHalf2x16(ba);
 // Selected by the render-target probe. GLSL packing rounds to nearest;
 // restore truncation only on drivers that use it for half-float storage.
 rg-=uint(roundedRG.x>value.r)+65536u*uint(roundedRG.y>value.g);
 ba-=uint(roundedBA.x>value.b)+65536u*uint(roundedBA.y>value.a);
#endif
 return vec4(unpackHalf2x16(rg),unpackHalf2x16(ba));
}
vec4 weatherDisplay(vec4 front,vec4 back){
 front=weatherHalf(front);back=weatherHalf(back);
 vec4 surface=vec4(0.);
 if(uv.y<=uSurfaceFraction)surface=texelFetch(uSurface,ivec2(gl_FragCoord.xy),0);
 if(surface.a>=1.)return displayColor(surface.rgb/uSceneScale*front.a+front.rgb/uSceneScale);
 vec3 d=ray(),L=textureLod(uWeatherScene,uv,0.).rgb/uSceneScale;
 float solarVisibility=uEclipse*smoothstep(-.006,.008,uSun.y);
 float halo=solarHalo(d);
 L+=transmission(uTrans,uObserverHeight,uSun.y)*halo*solarVisibility;
 if(surface.a>0.&&surface.a<1.){
  vec3 skyL=L*back.a+back.rgb/uSceneScale;
  vec3 groundL=surface.rgb/uSceneScale*front.a+front.rgb/uSceneScale*surface.a;
  L=skyL*(1.-surface.a)+groundL;
 }else{
  L=L*(1.-surface.a)+surface.rgb/uSceneScale;
  L=L*front.a+front.rgb/uSceneScale;
 }
 return displayColor(L);
}
