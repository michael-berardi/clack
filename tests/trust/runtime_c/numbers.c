/* Decimals: the way out and the way in against the C library. */
#include "clack_rt.c"
static uint64_t seed=88172645463325252ull; static uint64_t rnd(void){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed*0x2545F4914F6CDD1Dull;}
/* the way before: fewest digits by trial */
static int trial(double v,char*d,int*pw,int single){char buf[64];int n=0,ex=0;for(int p=0;p<=16;++p){snprintf(buf,64,"%.*e",p,v);char*e=strchr(buf,'e');ex=atoi(e+1);n=0;for(char*q=buf;q<e;++q)if(digit(*q))d[n++]=*q;
 if(single?strtof(buf,NULL)==(float)v:strtod(buf,NULL)==v)break;
 uint64_t m=0;for(int i=0;i<n;++i)m=m*10+(unsigned)(d[i]-'0');int be;if(frexp(v,&be)==0.5&&n>1){snprintf(buf,64,"%llue%d",(unsigned long long)m+1,ex-n+1);if(single?strtof(buf,NULL)==(float)v:strtod(buf,NULL)==v){int c=snprintf(d,24,"%llu",(unsigned long long)m+1);ex+=c-n;n=c;break;}}}
 while(n>1&&d[n-1]=='0')--n;*pw=ex;return n;}
static long bad;
static void one(double v){ if(!(v>0)||!isfinite(v))return; char a[32],b[32];int x,y,n=decimal_digits(v,a,&x),m=trial(v,b,&y,0); if(n!=m||x!=y||memcmp(a,b,n)){if(bad++<20)printf("W %a new %.*s e%d old %.*s e%d\n",v,n,a,x,m,b,y);} }
static void onef(float v){ if(!(v>0)||!isfinite(v))return; char a[32],b[32];int x,y,n=decimal_digits_f32(v,a,&x),m=trial(v,b,&y,1); if(n!=m||x!=y||memcmp(a,b,n)){if(bad++<20)printf("WF %a new %.*s e%d old %.*s e%d\n",v,n,a,x,m,b,y);} }
static void rd(const char*s){ ClackString t={(char*)s,strlen(s),0};double d;float f;bool o=clack_str_parse_f64(t,&d),q=clack_str_parse_f32(t,&f);double e=strtod(s,NULL);float g=strtof(s,NULL); if(!o||!q||memcmp(&d,&e,8)||memcmp(&f,&g,4)){if(bad++<20)printf("R %s %a %a | %a %a\n",s,d,e,f,g);} }
static void both_ways(long N) {
 for(int e=-1074;e<1024;++e){double p=ldexp(1,e);one(p);one(nextafter(p,0));one(nextafter(p,INFINITY));} for(int e=-149;e<128;++e){float p=ldexpf(1,e);onef(p);onef(nextafterf(p,0));onef(nextafterf(p,INFINITY));}
 for(long i=0;i<N;++i){uint64_t r=rnd();double d;memcpy(&d,&r,8);one(fabs(d));uint32_t q=(uint32_t)rnd();float f;memcpy(&f,&q,4);onef(fabsf(f));
  one((double)(rnd()%1000000)/ (double[]){1,10,100,1000,1e4}[rnd()%5]); one((double)(rnd()>>(rnd()%64)));
  char b[900]; if(isfinite(d)){snprintf(b,99,"%.*e",(int)(rnd()%25),d);rd(b);} if(isfinite(f)){snprintf(b,99,"%.*e",(int)(rnd()%14),(double)f);rd(b);}
  int n=1+rnd()%24;char*t=b;for(int k=0;k<n;++k){if(k==(int)(rnd()%n)&&!memchr(b,'.',t-b))*t++='.';*t++='0'+rnd()%10;} snprintf(t,20,"e%d",(int)(rnd()%700)-350);rd(b);
  /* exactly half way between two, and one digit beside it */
  if(i%8==0){uint64_t h=rnd();double x;memcpy(&x,&h,8);x=fabs(x);if(x<1e200&&x>1e-200){ x=ldexp(1+ (rnd()>>12)*0x1p-52,(int)(rnd()%120)-60); int ee;frexp(x,&ee); /* x + half ulp exactly, by long double-free text */ snprintf(b,800,"%.300f",x); double y=nextafter(x,INFINITY); (void)y;
     float fx=(float)x; double half=((double)fx+(double)nextafterf(fx,INFINITY))/2; snprintf(b,800,"%.*f",200,half); rd(b); size_t L=strlen(b); b[L-1]='1'; rd(b);} }
 }
 }
static void with_decimals(long N) { long quick = 0; char b[1200],o[64];for(long i=0;i<N;++i){double v;switch(rnd()%5){case 0:{uint64_t r=rnd();memcpy(&v,&r,8);break;}case 1:v=(double)(int64_t)(rnd()%2000001-1000000)/8;break;case 2:v=(double)(rnd()%100000)/1000;break;case 3:v=ldexp((double)(rnd()>>11),-(int)(rnd()%140));break;default:v=(double)(rnd()%4000)/ (double)(1<<rnd()%12);}
 if(!isfinite(v))continue;int d=rnd()%22;snprintf(b,1200,"%.*f",d,v);size_t n=decimal_fixed(o,v,d);if(n){++quick;if(n!=strlen(b)||memcmp(o,b,n)){if(bad++<9)printf("%a %d %s | %.*s\n",v,d,b,(int)n,o);}}
 ClackString s=clack_str_f64_as(v,d,false,false," ",0,0);if(strcmp(s.data,b)){if(bad++<9)printf("as %s %s\n",s.data,b);}clack_str_drop(&s);
 snprintf(b,1200,"%.17g",v);s=clack_str_from_f64(v);if(strtod(s.data,NULL)!=v)++bad,printf("rt %s\n",s.data);clack_str_drop(&s);}
 if (quick < N / 2) { printf("only %ld of %ld the quick way\n", quick, N); ++bad; } }
/* Every power of ten, for test_runtime_model.sh to hold beside the exact one. */
static int powers(void) { for (int k = TEN_LEAST; k <= TEN_MOST; ++k) { clack_u128 t = ten_bits(k); printf("%d %016llx%016llx\n", k, (unsigned long long)(t >> 64), (unsigned long long)t); } return 0; }
int main(int c, char **v) { (void)v; if (c > 1) return powers(); both_ways(20000); with_decimals(100000); if (bad) printf("%ld wrong\n", bad); return bad != 0; }
