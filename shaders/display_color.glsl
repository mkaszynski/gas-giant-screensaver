uniform float uOpacity;
vec3 tonemap(vec3 x){return clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.,1.);}
vec4 displayColor(vec3 L){
 vec3 mapped=pow(tonemap(L*uExposure),vec3(1./2.2));
 float dither=(fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453)-.5)/255.;
 return vec4((mapped+dither)*uOpacity,uOpacity);
}
float solarHalo(vec3 direction){
 float angle=acos(clamp(dot(direction,uSun),-1.,1.));
 return .42*exp(-.5*pow(angle/.006,2.))+.035*exp(-.5*pow(angle/.024,2.));
}
