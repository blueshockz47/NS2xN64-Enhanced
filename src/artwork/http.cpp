// SPDX-License-Identifier: GPL-2.0-or-later
#include "artwork.h"
#include <curl/curl.h>
namespace ns2art {
namespace {
struct Transfer { Bytes* bytes; const Cancel* cancel; bool limit=false; };
size_t receive(char* data,size_t size,size_t n,void* context) {
    auto& t=*static_cast<Transfer*>(context);
    if(!size||*t.cancel)return 0;
    if(n>(MaxPng-t.bytes->size())/size){t.limit=true;return 0;}
    const auto count=size*n;
    try{t.bytes->insert(t.bytes->end(),data,data+count);}catch(...){return 0;}
    return count;
}
int progress(void* context,curl_off_t,curl_off_t,curl_off_t,curl_off_t) {
    return static_cast<const Cancel*>(context)->load()?1:0;
}
}
Fetch http_get(const std::string& url,Bytes& bytes,const Cancel& stop) {
    bytes.clear();
    if(stop||url.rfind("http://",0)!=0)return Fetch::Unavailable;
    auto* curl=curl_easy_init();
    if(!curl)return Fetch::Unavailable;
    Transfer transfer{&bytes,&stop};
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl,CURLOPT_PROXY,"");
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"http");
#else
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS,(long)CURLPROTO_HTTP);
#endif
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,1150L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,8000L);
    curl_easy_setopt(curl,CURLOPT_MAXFILESIZE_LARGE,(curl_off_t)MaxPng);
    curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress);
    curl_easy_setopt(curl,CURLOPT_XFERINFODATA,&stop);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,receive);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&transfer);
    const auto status=curl_easy_perform(curl);
    long response=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&response);
    curl_easy_cleanup(curl);
    if(!stop&&status==CURLE_OK&&response==200)return Fetch::Found;
    bytes.clear();
    if(stop)return Fetch::Unavailable;
    if(status==CURLE_FILESIZE_EXCEEDED||transfer.limit)return Fetch::TooLarge;
    if(status==CURLE_OK&&(response==401||response==403))return Fetch::Denied;
    if(status==CURLE_OK&&response>=300&&response<500)return Fetch::Missing;
    return Fetch::Unavailable;
}
}
