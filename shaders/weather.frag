#version 300 es
#define OBSERVATORY_WEATHER_EXPLICIT_ATMOSPHERE
precision highp float;
#ifdef OBSERVATORY_WEATHER_COMPUTE
vec2 uv;
vec2 weatherCachePixel;
uniform int uWeatherRowOffset;
vec4 color,skyWeather;
bool weatherNeedsSkyOutput=false;
#else
in vec2 uv;
layout(location=0)out vec4 color;
#ifdef OBSERVATORY_FUSED_WEATHER
vec4 skyWeather;
#else
layout(location=1)out vec4 skyWeather;
#endif
#endif
uniform highp sampler2D uSurface;
#include "atmosphere.glsl"
#include "scene.glsl"
#include "weather_common.glsl"
#include "weather_depth.glsl"
#include "atmospheric_optics.glsl"
uniform float uSceneScale;
uniform vec2 uWeatherResolution;
#if defined(OBSERVATORY_WEATHER_COMPUTE)||defined(OBSERVATORY_WEATHER_SKY_ONLY)||defined(OBSERVATORY_WEATHER_PIXEL_ONLY)
#ifdef OBSERVATORY_WEATHER_SKY_PASS
const bool uWeatherSkyPass=true;
#elif defined(OBSERVATORY_WEATHER_SKY_ONLY)
// Browser/native fragment caches never integrate ground-edge or foreground
// precipitation. Compile away those paths instead of keeping a uniform branch.
const bool uWeatherSkyPass=true;
#else
const bool uWeatherSkyPass=false;
#endif
uniform bool uWeatherCacheEnabled;
#else
uniform bool uWeatherSkyPass,uWeatherCacheEnabled;
#endif
uniform highp sampler3D uWeatherLightCache;
uniform highp sampler2D uWeatherRainCache;
vec2 weatherPixelPosition(){
#ifdef OBSERVATORY_WEATHER_COMPUTE
 return vec2(gl_GlobalInvocationID.xy)+vec2(0.,float(uWeatherRowOffset))+.5;
#else
 return gl_FragCoord.xy;
#endif
}
#include "weather_sky_cache.glsl"
vec2 cloudSunTransmission(vec3 p,float density,float lod){
 if(uSun.y<=-.08||uEclipse<=0.)return vec2(1.);
 float stepLength=clamp(uWeatherLayer.y*.25,.06,1.);
 float edge=smoothstep(12.,16.,max(abs(p.x),abs(p.z)));
 vec2 column=vec2(1.);
 if(edge<1.){
  vec3 cacheUV=vec3(p.xz/32.+.5,(weatherHeight(p,uObserverHeight)-uWeatherLayer.x)/uWeatherLayer.y);
  column=textureLod(uWeatherLightCache,cacheUV,0.).rg;
 }
 if(edge>0.){
  // Preserve the weight and first moment of the two broad far-column taps.
  // Local extinction and the detailed nearby solar cache remain unchanged.
  float distant=stepLength*2.3*weatherDensity(p+uSun*(stepLength*(2.55/2.3)),uObserverHeight,lod+1.);
  column=mix(column,exp(-distant*vec2(1.,.2)),edge);
 }
 // Fine local extinction preserves the illuminated cloud skin even when the
 // wider solar column is filtered through the quarter-kilometre light cache.
 return column*exp(-stepLength*density*.35*vec2(1.,.2));
}
float weatherRainDensity(vec3 column){
 float edge=smoothstep(24.,32.,max(abs(column.x),abs(column.z)));
 float density=0.;
 if(edge<1.){
  density=textureLod(uWeatherRainCache,column.xz/64.+.5,0.).r;
 }
 if(edge>0.)density=mix(density,weatherDensity(column,uObserverHeight,2.),edge);
 return density;
}

// No per-frame dither or stochastic reprojection: bounded, stable quadrature
// produces clean screenshots and avoids temporal trails on moons and ridges.
#ifdef OBSERVATORY_NATIVE_PREPARED_RAY
// The geographic transform is linear. Prepare its ray and height coefficients
// once per optical column instead of multiplying a matrix at every density tap.
vec3 densityRayNoise,densityRayRegion,densityNoiseOrigin,densityRegionOrigin,densityHeightFrame;
float densityCurvature;
float marchDensity(vec3 direction,float distance,float lod){
 float height=uObserverHeight+direction.y*distance+densityCurvature*distance*distance;
 vec3 q=densityNoiseOrigin+densityRayNoise*distance+densityHeightFrame*height;
 vec3 region=densityRegionOrigin+densityRayRegion*distance;
 return weatherDensityAt(height,q,region,lod)*(1.-smoothstep(75.,100.,distance));
}

// Issue independent primary/regional reads for both Gaussian positions before
// resolving either density. Fine erosion remains conditional and unchanged.
vec2 marchDensityPair(vec3 direction,vec2 distance,float lod){
 vec2 height=uObserverHeight+direction.y*distance+densityCurvature*distance*distance;
 vec3 qa=densityNoiseOrigin+densityRayNoise*distance.x+densityHeightFrame*height.x;
 vec3 qb=densityNoiseOrigin+densityRayNoise*distance.y+densityHeightFrame*height.y;
 vec3 ra=densityRegionOrigin+densityRayRegion*distance.x;
 vec3 rb=densityRegionOrigin+densityRayRegion*distance.y;
 vec4 na=textureLod(uWeatherNoise,qa,lod),nb=textureLod(uWeatherNoise,qb,lod);
 float regionA=textureLod(uWeatherNoise,ra,1.).r,regionB=textureLod(uWeatherNoise,rb,1.).r;
 vec2 density=vec2(weatherDensitySampled(height.x,qa,na,regionA,lod),weatherDensitySampled(height.y,qb,nb,regionB,lod));
 return density*(1.-smoothstep(75.,100.,distance));
}

#else
float marchDensity(vec3 direction,float distance,float lod){
 return weatherDensity(direction*distance,uObserverHeight,lod)*(1.-smoothstep(75.,100.,distance));
}
#endif

#ifndef OBSERVATORY_WEATHER_COMPUTE
#include "weather_quadrature.glsl"
#endif
vec4 integrateWeather(vec3 d,float end,bool allowSkyCache){
#ifdef OBSERVATORY_WEATHER_NO_VOLUME
 // CPU bounds prove this ray cannot enter the lower cloud volume:
 // either above its top and outward, or below its base with the inner-sphere
 // exit beyond the 100 km endpoint. All other layers retain their evaluation.
 float start=0.,finish=0.;
#else
 vec2 outer=weatherShell(vec3(0.),d,uWeatherLayer.x+uWeatherLayer.y,uObserverHeight);
 vec2 inner=weatherShell(vec3(0.),d,uWeatherLayer.x,uObserverHeight);
 float start=max(0.,outer.x),finish=min(end,outer.y);
 // Above the layer looking down: the bottom is the near inner intersection.
 if(uObserverHeight>uWeatherLayer.x&&inner.x>0.)finish=min(finish,inner.x);
 // Below the layer looking up: start on the far inner intersection.
 if(uObserverHeight<uWeatherLayer.x)start=max(start,inner.y);
#endif
 vec3 L=vec3(0.);float T=1.;
 // Keep short paths inexpensive. Long grazing paths need more intervals:
 // 48 midpoint samples alias the cloud field into horizontal bands.
 float span=max(0.,finish-start),baseStep=span/clamp(span/.15,12.,96.);
 if(uWeatherSkyPass&&span<=0.)return vec4(0.,0.,0.,1.);
 bool reused=false;
 if(span>0.&&allowSkyCache){
  vec4 cached;
  reused=cachedSkyWeather(d,cached);
  if(reused){L=cached.rgb/uSceneScale;T=cached.a;}
 }
 if(span>0.&&!reused){
  vec3 viewSky=sky(d);
  WeatherLighting lightingTerms=weatherLighting(d);
  lightingTerms.ambient+=lightingTerms.planet;
  vec3 dropletPhase=cloudOpticsPhase(d,lightingTerms.forward);
#ifdef OBSERVATORY_NATIVE_PREPARED_RAY
  vec3 frameRay=weatherPoint(d);
  densityRayNoise=frameRay/14.;densityRayRegion=frameRay/384.;
  densityNoiseOrigin=uWeatherFrame[1]*(uObserverHeight/14.)+uWeatherOffset;
  densityRegionOrigin=uWeatherFrame[1]*(uObserverHeight/384.)+uWeatherRegionalOffset;
  densityHeightFrame=uWeatherFrame[1]*(2./14.);
  densityCurvature=dot(d.xz,d.xz)/(2.*Rg);
#endif
  float position=start;
  for(int i=0;i<96;++i){
   if(position>=finish)break;
   // Preserve fine quadrature in transparent skins and silhouettes. Deep in
   // an opaque body, smoothly enlarge steps where little radiance can escape.
   float stepLength=min(finish-position,baseStep*(1.+2.*(1.-smoothstep(.02,.2,T))));
   float distance=position+stepLength*.5;
   vec3 p=d*distance;
   float footprint=max(.001,distance*uTanFov*2./uWeatherResolution.y);
   float lod=weatherDensityLod(footprint);
#ifdef OBSERVATORY_WEATHER_COMPUTE
   float density;
   // Two-point Gaussian quadrature resolves density between coarse march
   // positions. Evaluate lighting once at the density-weighted centroid.
   // Very short steps already resolve the cloud cells and need only one tap.
   if(stepLength>.06){
    float a=position+stepLength*.2113248654,b=position+stepLength*.7886751346;
    float da=marchDensity(d,a,lod),db=marchDensity(d,b,lod);
    density=.5*(da+db);
    float moment=.5*(a*da+b*db),weight=smoothstep(.06,.12,stepLength);
    // Blend quadratures continuously; crossing a step-size threshold cannot
    // draw another contour or make a cloud jump during slow camera motion.
    if(weight<1.){
     float middle=marchDensity(d,distance,lod);
     density=mix(middle,density,weight);
     moment=mix(distance*middle,moment,weight);
    }
    if(density>.00001)distance=moment/density;
    p=d*distance;
   }else density=marchDensity(d,distance,lod);
#else
   float density=weatherStepDensity(d,position,stepLength,lod,distance);
   p=d*distance;
#endif
   position+=stepLength;
   if(density>.001){
    float segmentT=exp(-density*stepLength);
    float extinction=1.-segmentT;
    // Cached nearby columns and the broad far tap light rims and storm cores.
    vec2 shadow=cloudSunTransmission(p,density,lod);
    // Combine scalar solar weights before the vector multiplication. The
    // surface path retains its original evaluation order; volume roundoff is
    // bounded by the rendered-reference regression test.
    vec3 solar=transmission(uTrans,weatherHeight(p,uObserverHeight),uSun.y)*lightingTerms.sunlit;
    vec3 lighting=solar*(dropletPhase*shadow.x+.032*(.35+.65*shadow.y))+lightingTerms.ambient;
#ifndef OBSERVATORY_WEATHER_CALM
    if(uWeatherFlash.w>0.){
     vec3 delta=p-vec3(uWeatherFlash.x,uWeatherFlash.y-uObserverHeight,uWeatherFlash.z);
     lighting+=vec3(.90,.94,1.)*uWeatherFlash.w*exp(-dot(delta,delta)/18.);
    }
#endif
    float meanHeight=max(0.,.5*(uObserverHeight+weatherHeight(p,uObserverHeight)));
    vec3 air=exp(-distance*(betaR*exp(-meanHeight/8.)+betaM*1.11*exp(-meanHeight/1.2)));
    lighting=lighting*air+viewSky*(1.-air);
    L+=T*extinction*lighting;T*=segmentT;
    if(T<.0001)break;
   }
  }
 }
 if(uWeatherSkyPass)return vec4(min(vec3(60000.),L*uSceneScale),T);
 // High thin ice clouds are a distinct layer, kept optically thin in fair
 // weather. The giant is usually visible between lower cloud banks.
 vec2 high=weatherShell(vec3(0.),d,9.5,uObserverHeight);
 float highDistance=high.x>0.?high.x:high.y;
 if(uWeatherKind.w>.001&&highDistance>0.&&highDistance<end){
  float tau=weatherCirrus(d*highDistance)/max(.2,abs(d.y))*(1.-smoothstep(70.,100.,highDistance));
  float a=1.-exp(-tau);
  // Zero opacity is an exact identity; avoid unused lighting lookups.
  if(a>0.){
  WeatherLighting terms=weatherLighting(d);
  vec3 light=weatherLightPrepared(terms,9.5,exp(-.1*vec2(1.,.2)));
  light+=transmission(uTrans,9.5,uSun.y)*terms.sunlit*exp(-.1)*
         (iceOpticsPhase(d,terms.forward)-vec3(terms.forward));
  if(highDistance<start){L=light*a+L*(1.-a);T*=1.-a;}
  else {L+=T*light*a;T*=1.-a;}
  }
 }
 // A shallow moisture-dependent aerosol/fog bank sits in valleys and above
 // water. Integrate height, including curvature, rather than a screen overlay.
 float fogColumn=0.,rainColumn=0.;vec3 rainMoment=vec3(0.);
 float rainStart=0.,rainSpan=0.;
 if(uWeatherRain>.02){
  vec2 rainShell=weatherShell(vec3(0.),d,uWeatherLayer.x,uObserverHeight);
  rainStart=max(0.,rainShell.x);
  rainSpan=max(0.,min(end,rainShell.y)-rainStart);
 }
 if(uWeatherLayer.z>0.||uWeatherRain>.02)for(int i=0;i<4;++i){
  vec3 p=d*((float(i)+.5)*end*.25);
  float h=weatherHeight(p,uObserverHeight);
  fogColumn+=exp(-max(0.,h-uWeatherLayer.w)/.30);
  if(uWeatherRain>.02&&rainSpan>0.){
   p=d*(rainStart+(float(i)+.5)*rainSpan*.25);
   h=weatherHeight(p,uObserverHeight);
   // Distant precipitation curtains descend from the same cloud cells. From
   // airplane height these are volumes, not large raindrops on the camera.
   vec3 column=p+vec3(0.,uWeatherLayer.x+uWeatherLayer.y*.38-h,0.);
   float rain=weatherRainDensity(column);
   float weight=rain*smoothstep(0.,.20,h)*rainSpan/max(.001,end);
   rainColumn+=weight;rainMoment+=p*weight;
  }
 }
 float fogOptical=min(5.,end*.25*(fogColumn*uWeatherLayer.z+rainColumn*uWeatherRain*.025));
 float fogT=exp(-fogOptical);
 // With unit transmission, the entire foreground composite is an identity.
 if(fogT==1.)return vec4(min(L*uSceneScale,vec3(60000.)),T);
 vec3 viewSky=sky(d);
 vec3 fogLight=viewSky+transmission(uTrans,uWeatherLayer.w,uSun.y)*
                max(0.,uSun.y)*uEclipse*.03+vec3(.97,.98,1.)*uPlanetLight*.15;
 vec3 point=rainColumn>1.e-6?rainMoment/rainColumn:d*(end*.5);
 fogLight=precipitationOptics(d,fogLight,transmission(uTrans,uWeatherLayer.w,uSun.y)*uEclipse,
                             fogColumn*uWeatherLayer.z,rainColumn*uWeatherRain*.025,point);
 // Foreground haze attenuates both the sky and clouds; no duplicate dry-air
 // scattering, which the terrain and atmosphere passes already integrate.
 L=L*fogT+fogLight*(1.-fogT);T*=fogT;
 return vec4(min(L*uSceneScale,vec3(60000.)),T);
}

#ifdef OBSERVATORY_FUSED_WEATHER
#include "weather_composite.glsl"
#endif
void main(){
 vec3 d=weatherRay(uv);
 float coverage=0.;
 if(uv.y<uSurfaceFraction)coverage=texelFetch(uSurface,ivec2(uv*uResolution),0).a;
 bool edge=coverage>0.&&coverage<1.;
#ifdef OBSERVATORY_EMPTY_CERTIFICATE_CACHE
 weatherGroundColumn=coverage>=1.;
#endif
#ifdef OBSERVATORY_WEATHER_COMPUTE
 weatherNeedsSkyOutput=edge;
#endif
 float distance=weatherDepth(uv,d,coverage);
 bool reused=false;
 if(uWeatherSkyPass&&coverage>0.){color=vec4(0.,0.,0.,-1.);reused=true;}
 if(!reused)color=integrateWeather(d,min(100.,distance),!uWeatherSkyPass&&uWeatherCacheEnabled&&(coverage==0.
#ifdef OBSERVATORY_EMPTY_CERTIFICATE_CACHE
 ||weatherGroundColumn
#endif
 ));
 // Only partially covered pixels need both paths. The post pass combines their
 // original MSAA coverage, so opaque land cannot erase the cloudy sky beside it.
 skyWeather=vec4(0.,0.,0.,1.);
 if(edge&&!uWeatherSkyPass)skyWeather=integrateWeather(d,100.,false);
#ifdef OBSERVATORY_FUSED_WEATHER
 color=weatherDisplay(color,skyWeather);
#endif
}
