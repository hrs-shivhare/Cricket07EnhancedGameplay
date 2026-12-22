#define _CRT_SECURE_NO_WARNINGS
#include "config.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <float.h>
#include <errno.h>

static char *trim(char *s) {
    char *end;
    while(isspace((unsigned char)*s)) ++s;
    end=s+strlen(s);
    while(end>s && isspace((unsigned char)end[-1])) --end;
    *end=0;return s;
}
static int same(const char *a,const char *b) {return !_stricmp(a,b);}
static int canonical_equal(const char *a,const char *b) {
    size_t na=strlen(a),nb=strlen(b);
    if(na>=3 && !strcmp(a+na-3,"_01")) na-=3;
    if(nb>=3 && !strcmp(b+nb-3,"_01")) nb-=3;
    return na==nb && !_strnicmp(a,b,na);
}
const SV_Shot *SV_FindShot(const SV_Config *c,const char *name) {
    if(!c || !name) return NULL;
    for(size_t i=0;i<c->count;++i)
        if(canonical_equal(c->shots[i].name,name)) return &c->shots[i];
    return NULL;
}
static int number(const char *text,double *out) {
    char *end;double v;
    errno=0;v=strtod(text,&end);
    if(end==text || *end || errno==ERANGE || !isfinite(v) || fabs(v)>FLT_MAX) return 0;
    *out=v;return 1;
}
static int fail(char *error,size_t size,const char *file,unsigned line,const char *why) {
    if(error && size) snprintf(error,size,"%s:%u: %s",file,line,why);
    return 0;
}
static int valid_name(const char *s) {
    size_t n=strlen(s);
    if(!n || n>=sizeof(((SV_Shot *)0)->name)) return 0;
    for(size_t i=0;i<n;++i)
        if(!(isalnum((unsigned char)s[i]) || s[i]=='_')) return 0;
    return 1;
}
/* Component 0=yaw, 1=pitch, 2=power. Bounds need not be sorted. */
static int set_value(const char *text,SV_Values *target,unsigned component) {
    double v;
    if(!number(text,&v) || (component==1 && fabs(v)>90) ||
       (component==2 && v<0)) return 0;
    if(component==0) target->yaw=v;
    else if(component==1) target->pitch=v;
    else target->power=v;
    return 1;
}
static int read_file(const wchar_t *path,int zone,SV_Config *c,char *err,size_t cap) {
    static const char *labels[]={"VeryEarly.ini","Early.ini","Ideal.ini","Late.ini","VeryLate.ini"};
    static const char *range_keys[]={"MinYaw","MaxYaw","MinPitch","MaxPitch","MinPower","MaxPower"};
    static const char *ideal_keys[]={"EarlyYaw","IdealYaw","LateYaw","EarlyPitch","IdealPitch","LatePitch",
                                    "EarlyPower","IdealPower","LatePower"};
    const char *label=labels[zone];
    FILE *f=_wfopen(path,L"rb");
    char buffer[1024];unsigned line=0;int section=-1,ok=1;
    size_t sections=0;
    if(!f) return fail(err,cap,label,0,"cannot open file");
    while(fgets(buffer,sizeof(buffer),f)) {
        char *p,*end,*separator,*key,*value;
        ++line;
        if(!strchr(buffer,'\n') && !feof(f)) {ok=fail(err,cap,label,line,"line exceeds 1022 bytes");break;}
        p=buffer;
        if(line==1 && strlen(p)>=3 && (unsigned char)p[0]==0xef &&
           (unsigned char)p[1]==0xbb && (unsigned char)p[2]==0xbf) p+=3;
        p=trim(p);if(!*p || *p==';' || *p=='#') continue;
        end=strpbrk(p,";#");if(end) *end=0;
        p=trim(p);if(!*p) continue;
        if(*p=='[') {
            end=strchr(p,']');
            if(!end || *trim(end+1)) {ok=fail(err,cap,label,line,"invalid section");break;}
            *end=0;p=trim(p+1);
            if(!valid_name(p)) {ok=fail(err,cap,label,line,"invalid shot name");break;}
            if(zone==0) {
                if(c->count>=SV_MAX_SHOTS || SV_FindShot(c,p)) {
                    ok=fail(err,cap,label,line,"duplicate shot or too many sections");break;
                }
                section=(int)c->count++;
                memcpy(c->shots[section].name,p,strlen(p)+1);
            } else {
                if(sections>=c->count || !canonical_equal(c->shots[sections].name,p)) {
                    ok=fail(err,cap,label,line,"shot names/order differ from VeryEarly.ini");break;
                }
                section=(int)sections;
            }
            ++sections;
            continue;
        }
        if(section<0) {ok=fail(err,cap,label,line,"value before section");break;}
        separator=strpbrk(p,":=");
        if(!separator) {ok=fail(err,cap,label,line,"expected Key:Value or Key=Value");break;}
        *separator=0;key=trim(p);value=trim(separator+1);
        SV_Shot *shot=&c->shots[section];
        unsigned count=zone==2?9u:6u,k;
        for(k=0;k<count;++k) if(same(key,zone==2?ideal_keys[k]:range_keys[k])) break;
        if(k==count) {ok=fail(err,cap,label,line,"unknown parameter key");break;}
        unsigned bit=1u<<k,component=zone==2?k/3:k/2;
        SV_Values *target=zone==2?&shot->anchors.ideal[k%3]:
            (k%2?&shot->anchors.maximum[zone]:&shot->anchors.minimum[zone]);
        if((shot->fields[zone]&bit) || !set_value(value,target,component)) {
            ok=fail(err,cap,label,line,"invalid/duplicate value; power >= 0, pitch within [-90,90]");break;
        }
        shot->fields[zone]|=bit;
    }
    if(ferror(f)) ok=fail(err,cap,label,line,"read error");
    fclose(f);
    if(ok && (!sections || sections!=c->count))
        return fail(err,cap,label,line,"missing shot sections; must match VeryEarly.ini");
    if(ok) for(size_t i=0;i<c->count;++i)
        if(c->shots[i].fields[zone]!=(zone==2?0x1ffu:0x3fu))
            return fail(err,cap,label,line,"each shot requires every zone parameter");
    return ok;
}
static int file_path(const wchar_t *directory,const wchar_t *name,wchar_t path[1024]) {
    size_t n=wcslen(directory),k=wcslen(name);
    if(!n || n+k+2>1024) return 0;
    memcpy(path,directory,n*sizeof(*path));
    if(path[n-1]!=L'\\' && path[n-1]!=L'/') path[n++]=L'\\';
    memcpy(path+n,name,(k+1)*sizeof(*path));return 1;
}
int SV_LoadConfig(const wchar_t *directory,SV_Config *out,char *error,size_t cap) {
    static const wchar_t *files[]={L"VeryEarly.ini",L"Early.ini",L"Ideal.ini",L"Late.ini",L"VeryLate.ini"};
    SV_Config c;wchar_t path[1024];
    if(!directory || !out) return fail(error,cap,"config",0,"null argument");
    memset(&c,0,sizeof(c));
    for(int z=0;z<5;++z) {
        if(!file_path(directory,files[z],path)) return fail(error,cap,"config",0,"directory path is too long or empty");
        if(!read_file(path,z,&c,error,cap)) return 0;
    }
    for(size_t i=0;i<c.count;++i) if(!SV_ValidAnchors(&c.shots[i].anchors))
        return fail(error,cap,c.shots[i].name,0,"invalid zone parameters");
    *out=c;if(error && cap) *error=0;return 1;
}
