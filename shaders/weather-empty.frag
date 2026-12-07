#version 300 es
precision highp float;
in vec2 uv;
out float result;
uniform highp sampler2D uSurface;
uniform vec2 uWeatherResolution,uWeatherCertificateResolution;
uniform vec3 uWeatherShapeGradient,uWeatherRegionalGradient;
#include "atmosphere.glsl"
#include "scene.glsl"
#include "weather_common.glsl"
#include "weather_depth.glsl"
bool emptyWeatherCone(vec3 d){
 if(weatherStorm!=0.)return false;
 vec2 cells=uWeatherCertificateResolution;
 float cone=min(2.00001,uTanFov*length(vec2(uResolution.x/uResolution.y,1.)/cells)*1.0001+.000002);
 float low=max(-1.,d.y-cone),high=min(1.,d.y+cone),radius=Rg+uObserverHeight;
 float top=uWeatherLayer.x+uWeatherLayer.y;
 if(uObserverHeight>top){
  float tangent=-sqrt(max(0.,(uObserverHeight-top)*(2.*Rg+uObserverHeight+top)))/radius;
  if(high>=tangent)return false;
 }
 vec2 outerLow=weatherShell(vec3(0.),vec3(0.,low,0.),top,uObserverHeight);
 vec2 outerHigh=weatherShell(vec3(0.),vec3(0.,high,0.),top,uObserverHeight);
 vec2 innerLow=weatherShell(vec3(0.),vec3(0.,low,0.),uWeatherLayer.x,uObserverHeight);
 vec2 innerHigh=weatherShell(vec3(0.),vec3(0.,high,0.),uWeatherLayer.x,uObserverHeight);
 float start=max(0.,min(outerLow.x,outerHigh.x));
 float finish=min(100.,max(outerLow.y,outerHigh.y));
 if(uObserverHeight>uWeatherLayer.x){
  float tangent=-sqrt(max(0.,(uObserverHeight-uWeatherLayer.x)*(2.*Rg+uObserverHeight+uWeatherLayer.x)))/radius;
  if(low<=tangent&&high>=tangent)return false;
  if(high<tangent)finish=min(finish,max(innerLow.x,innerHigh.x));
 }else if(uObserverHeight<uWeatherLayer.x)start=max(start,min(innerLow.y,innerHigh.y));
 start=max(0.,start-.002);finish=min(100.,finish+.002);
 if(finish<=start)return true;
 if(finish*2.*uTanFov/uWeatherResolution.y*(64./14.)>1.)return false;
 // Rounded-up derivatives of the actual uploaded noise, including wraps.
 vec3 shapeGradient=uWeatherShapeGradient;
 vec3 regionalGradient=uWeatherRegionalGradient;
 vec3 frame=weatherPoint(d),up=uWeatherFrame[1];
 float curve=dot(d.xz,d.xz)/Rg;
 vec3 first=(frame+2.*up*(d.y+curve*start))/14.;
 vec3 last=(frame+2.*up*(d.y+curve*finish))/14.;
 float coneSlope=cone*(length(shapeGradient)*(3.1/14.)+.318*length(regionalGradient)/384.);
 float slope=(dot(shapeGradient,max(abs(first),abs(last)))+.318*dot(regionalGradient,abs(frame))/384.+coneSlope)*1.01;
 float distance=start;
 for(int sampleIndex=0;sampleIndex<96;++sampleIndex){
  vec3 p=d*distance;
  float height=weatherHeight(p,uObserverHeight);
  vec3 q=weatherPoint(p+vec3(0.,uObserverHeight+height*2.,0.))/14.+uWeatherOffset;
  vec3 regionalPoint=weatherPoint(p+vec3(0.,uObserverHeight,0.))/384.+uWeatherRegionalOffset;
  vec4 n=textureLod(uWeatherNoise,q,0.);
  float regional=textureLod(uWeatherNoise,regionalPoint,1.).r;
  float threshold=mix(.79,.26,clamp(uWeatherKind.x+(regional-.5)*.6,0.,1.));
  float margin=threshold-dot(n,vec4(.55,.27,.12,.06))-coneSlope*distance-.008;
  if(margin<=0.)return false;
  float stepLength=margin/max(.000001,slope)*.98;
  if(distance+stepLength>=finish)return true;
  if(stepLength<.00001||distance+stepLength<=distance)return false;
  distance+=stepLength;
 }
 return false;
}
void main(){
 result=0.;
 if(uv.y>=uSurfaceFraction)return;
 float coverage=texelFetch(uSurface,ivec2(uv*uResolution),0).a;
 if(coverage>=1.&&emptyWeatherCone(weatherRay(uv)))result=1.;
}
