/* The renderer's reader of router answers (UPnP), with net.c included as it is. */
#include "../../src/renderer/net.c"
#include "check.h"

int main(void)
{
    Url u;
    char v[32], tiny[4];
    CHECK("host, port and path", parse_url("http://192.168.1.1:49000/root.xml", &u) && !strcmp(u.host, "192.168.1.1") && u.port == 49000 && !strcmp(u.path, "/root.xml"));
    CHECK("no port is 80, no path is /", parse_url("http://router", &u) && u.port == 80 && !strcmp(u.path, "/"));
    CHECK("https is refused", !parse_url("https://router/", &u));
    CHECK("no host is refused", !parse_url("http:///x", &u));
    CHECK("port 0 is refused", !parse_url("http://router:0/", &u));
    char lng[400] = "http://";
    memset(lng + 7, 'a', 300); lng[307] = 0;
    CHECK("a host that is too long is refused", !parse_url(lng, &u));

    const char *reply = "<s:Body><u:R><NewExternalIPAddress> 203.0.113.7 </NewExternalIPAddress></u:R></s:Body>";
    CHECK("the address is read, without the spaces", xml_tag(reply, "NewExternalIPAddress", v, sizeof v) && !strcmp(v, "203.0.113.7"));
    CHECK("a tag with a namespace is read", xml_tag("<a><s:Code>718</s:Code></a>", "Code", v, sizeof v) && !strcmp(v, "718"));
    CHECK("a missing tag gives nothing", !xml_tag(reply, "errorCode", v, sizeof v));
    CHECK("a tag that never closes gives nothing", !xml_tag("<a><Code>718", "Code", v, sizeof v));
    CHECK("a long value is cut to the space there is", xml_tag(reply, "NewExternalIPAddress", tiny, sizeof tiny) && strlen(tiny) < sizeof tiny);
    CHECK("home addresses are private", private_ip("192.168.0.2") && private_ip("10.1.2.3") && private_ip("172.16.0.1"));
    CHECK("a public address is not", !private_ip("203.0.113.7"));
    return g_failed;
}
