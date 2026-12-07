uniform vec2 uResolution;
uniform vec3 uForward,uRight,uUp,uSun;
uniform highp sampler2D uSky,uTrans;
uniform float uTanFov,uExposure,uPlanetLight,uEclipse,uDarkGain,uObserverHeight;
#ifndef OBSERVATORY_WEATHER_COMPUTE
vec3 ray(){vec2 p=(gl_FragCoord.xy/uResolution*2.-1.)*vec2(uResolution.x/uResolution.y,1.)*uTanFov;return normalize(uForward+uRight*p.x+uUp*p.y);}
#endif
// Decorative night lift is kept in display space; it must not drown physical
// emission or grow brighter when the dark-scene exposure increases.
vec3 skyFloor(vec3 d){
 float night=1.-smoothstep(-.18,-.06,uSun.y);
 vec3 floorLight=vec3(.000020,.000032,.000050)*night*(1.+.6*pow(1.-abs(d.y),2.));
 floorLight+=vec3(.0000007,.000001,.000002)*(1.+uPlanetLight*25.);
 return floorLight/uDarkGain;
}
vec3 sky(vec3 d){
#if defined(OBSERVATORY_WEATHER_COMPUTE) || defined(OBSERVATORY_WEATHER_EXPLICIT_ATMOSPHERE)
 return textureLod(uSky,skyUV(d),0.).rgb+skyFloor(d);
#else
 return texture(uSky,skyUV(d)).rgb+skyFloor(d);
#endif
}
vec3 viewT(vec3 d){return transmission(uTrans,uObserverHeight,d.y);}
