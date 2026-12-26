/* StayDine C backend - POSIX sockets + SQLite + OpenSSL.
   Demo/college-project server. For production, add TLS, rate limiting and stronger session handling. */
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <openssl/sha.h>
#include <signal.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_PORT 8080
#define BUF_SIZE 65536
static sqlite3 *db;

static void db_init(void) {
  const char *schema =
    "CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY AUTOINCREMENT,name TEXT NOT NULL,email TEXT UNIQUE NOT NULL,salt TEXT NOT NULL,password_hash TEXT NOT NULL,created_at TEXT DEFAULT CURRENT_TIMESTAMP);"
    "CREATE TABLE IF NOT EXISTS bookings(id INTEGER PRIMARY KEY AUTOINCREMENT,reference TEXT UNIQUE NOT NULL,user_email TEXT,booking_json TEXT NOT NULL,total REAL NOT NULL,created_at TEXT DEFAULT CURRENT_TIMESTAMP);"
    "CREATE TABLE IF NOT EXISTS table_reservations(id INTEGER PRIMARY KEY AUTOINCREMENT,zone TEXT NOT NULL,table_label TEXT NOT NULL,slot TEXT NOT NULL,guest_count INTEGER DEFAULT 2,status TEXT DEFAULT 'confirmed',created_at TEXT DEFAULT CURRENT_TIMESTAMP);";
  char *err = NULL;
  if (sqlite3_open("staydine.db", &db) != SQLITE_OK || sqlite3_exec(db, schema, 0, 0, &err) != SQLITE_OK) {
    fprintf(stderr, "Database error: %s\n", err ? err : sqlite3_errmsg(db)); exit(1);
  }
  sqlite3_free(err);
}
static void hash_password(const char *salt, const char *pass, char out[SHA256_DIGEST_LENGTH*2+1]) {
  unsigned char digest[SHA256_DIGEST_LENGTH]; char input[1024];
  snprintf(input, sizeof(input), "%s:%s", salt, pass);
  SHA256((unsigned char*)input, strlen(input), digest);
  for (int i=0;i<SHA256_DIGEST_LENGTH;i++) sprintf(out+i*2, "%02x", digest[i]);
  out[SHA256_DIGEST_LENGTH*2]=0;
}
static void respond(int fd, int status, const char *type, const char *body) {
  char head[512]; int n = snprintf(head,sizeof(head),"HTTP/1.1 %d %s\r\nContent-Type: %s; charset=utf-8\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Headers: Content-Type\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",status,status==200?"OK":status==201?"Created":status==400?"Bad Request":status==401?"Unauthorized":status==404?"Not Found":"Error",type,strlen(body));
  send(fd,head,n,0); send(fd,body,strlen(body),0);
}
static void json(int fd,int status,const char *body){respond(fd,status,"application/json",body);}
static char *get_string(const char *body,const char *key,char *out,size_t cap) {
  char pat[128]; snprintf(pat,sizeof(pat),"\"%s\"",key); const char *p=strstr(body,pat); if(!p)return NULL;
  p=strchr(p,':'); if(!p)return NULL; p++; while(isspace((unsigned char)*p))p++; if(*p!='\"')return NULL; p++;
  size_t i=0; while(*p && *p!='\"' && i+1<cap){ if(*p=='\\' && p[1])p++; out[i++]=*p++; } out[i]=0; return out;
}
static double get_number(const char *body,const char *key) {
  char pat[128]; snprintf(pat,sizeof(pat),"\"%s\"",key); const char *p=strstr(body,pat); if(!p)return 0; p=strchr(p,':'); return p?strtod(p+1,NULL):0;
}
static void make_ref(char *out,size_t n){snprintf(out,n,"SD-%ld-%04d",(long)time(NULL),rand()%10000);}
static void handle_api(int fd,const char *method,const char *path,const char *body) {
  char name[128],email[180],pass[256],salt[33],hash[65],stored[65];
  if(!strcmp(method,"OPTIONS")){json(fd,200,"{}");return;}
  if(!strcmp(path,"/api/health") && !strcmp(method,"GET")){json(fd,200,"{\"ok\":true,\"service\":\"StayDine C API\"}");return;}
  if(!strcmp(path,"/api/register") && !strcmp(method,"POST")){
    if(!get_string(body,"name",name,sizeof(name))||!get_string(body,"email",email,sizeof(email))||!get_string(body,"password",pass,sizeof(pass))||strlen(pass)<6){json(fd,400,"{\"error\":\"Name, email and password (minimum 6 characters) are required\"}");return;}
    snprintf(salt,sizeof(salt),"%08x%08x%08x%08x",rand(),rand(),rand(),rand()); hash_password(salt,pass,hash);
    sqlite3_stmt *st; sqlite3_prepare_v2(db,"INSERT INTO users(name,email,salt,password_hash) VALUES(?,?,?,?)",-1,&st,0);
    sqlite3_bind_text(st,1,name,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,email,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,3,salt,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,4,hash,-1,SQLITE_TRANSIENT);
    int rc=sqlite3_step(st);sqlite3_finalize(st); if(rc!=SQLITE_DONE){json(fd,400,"{\"error\":\"Email already registered or invalid\"}");return;} json(fd,201,"{\"ok\":true,\"message\":\"Registration successful\"}");return;
  }
  if(!strcmp(path,"/api/login") && !strcmp(method,"POST")){
    if(!get_string(body,"email",email,sizeof(email))||!get_string(body,"password",pass,sizeof(pass))){json(fd,400,"{\"error\":\"Email and password are required\"}");return;}
    sqlite3_stmt *st;sqlite3_prepare_v2(db,"SELECT salt,password_hash,name FROM users WHERE email=?",-1,&st,0);sqlite3_bind_text(st,1,email,-1,SQLITE_TRANSIENT);
    if(sqlite3_step(st)!=SQLITE_ROW){sqlite3_finalize(st);json(fd,401,"{\"error\":\"Invalid email or password\"}");return;}
    snprintf(salt,sizeof(salt),"%s",sqlite3_column_text(st,0));snprintf(stored,sizeof(stored),"%s",sqlite3_column_text(st,1));snprintf(name,sizeof(name),"%s",sqlite3_column_text(st,2));sqlite3_finalize(st);hash_password(salt,pass,hash);
    if(strcmp(hash,stored)){json(fd,401,"{\"error\":\"Invalid email or password\"}");return;}
    char out[512];snprintf(out,sizeof(out),"{\"ok\":true,\"name\":\"%s\",\"email\":\"%s\"}",name,email);json(fd,200,out);return;
  }
  if(!strcmp(path,"/api/bookings") && !strcmp(method,"POST")){
    char user[180]="",ref[64],out[256];get_string(body,"userEmail",user,sizeof(user));make_ref(ref,sizeof(ref));double total=get_number(body,"grandTotal");
    sqlite3_stmt *st;sqlite3_prepare_v2(db,"INSERT INTO bookings(reference,user_email,booking_json,total) VALUES(?,?,?,?)",-1,&st,0);sqlite3_bind_text(st,1,ref,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,user,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,3,body,-1,SQLITE_TRANSIENT);sqlite3_bind_double(st,4,total);int rc=sqlite3_step(st);sqlite3_finalize(st);
    if(rc!=SQLITE_DONE){json(fd,400,"{\"error\":\"Could not save booking\"}");return;}snprintf(out,sizeof(out),"{\"ok\":true,\"reference\":\"%s\"}",ref);json(fd,201,out);return;
  }
  if(!strcmp(path,"/api/bookings") && !strcmp(method,"GET")){
    char out[32768]="{\"bookings\":[",row[1024];sqlite3_stmt *st;sqlite3_prepare_v2(db,"SELECT reference,user_email,total,created_at FROM bookings ORDER BY id DESC LIMIT 100",-1,&st,0);int first=1;
    while(sqlite3_step(st)==SQLITE_ROW){snprintf(row,sizeof(row),"%s{\"reference\":\"%s\",\"email\":\"%s\",\"total\":%.2f,\"createdAt\":\"%s\"}",first?"":",",sqlite3_column_text(st,0),sqlite3_column_text(st,1),sqlite3_column_double(st,2),sqlite3_column_text(st,3));if(strlen(out)+strlen(row)+32<sizeof(out))strcat(out,row);first=0;}sqlite3_finalize(st);strcat(out,"]}");json(fd,200,out);return;
  }
  if(!strcmp(path,"/api/tables") && !strcmp(method,"POST")){
    char zone[80],label[80],slot[80],out[200];if(!get_string(body,"zone",zone,sizeof(zone))||!get_string(body,"tableLabel",label,sizeof(label))||!get_string(body,"slot",slot,sizeof(slot))){json(fd,400,"{\"error\":\"zone, tableLabel and slot are required\"}");return;}
    sqlite3_stmt *st;sqlite3_prepare_v2(db,"INSERT INTO table_reservations(zone,table_label,slot) VALUES(?,?,?)",-1,&st,0);sqlite3_bind_text(st,1,zone,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,label,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,3,slot,-1,SQLITE_TRANSIENT);sqlite3_step(st);sqlite3_finalize(st);snprintf(out,sizeof(out),"{\"ok\":true,\"message\":\"Table reservation saved\",\"zone\":\"%s\",\"tableLabel\":\"%s\",\"slot\":\"%s\"}",zone,label,slot);json(fd,201,out);return;
  }
  json(fd,404,"{\"error\":\"API endpoint not found\"}");
}
static void serve_client(int fd){
  char *buf=calloc(1,BUF_SIZE);if(!buf){close(fd);return;}int got=recv(fd,buf,BUF_SIZE-1,0);if(got<=0){free(buf);close(fd);return;}
  char method[8],path[512];sscanf(buf,"%7s %511s",method,path);char *body=strstr(buf,"\r\n\r\n");body=body?body+4:"";
  if(!strncmp(path,"/api/",5)){handle_api(fd,method,path,body);}
  else if(!strcmp(method,"GET") && (!strcmp(path,"/")||!strcmp(path,"/index.html"))){FILE *f=fopen("public/index.html","rb");if(!f){respond(fd,404,"text/plain","index.html not found");}else{fseek(f,0,SEEK_END);long sz=ftell(f);rewind(f);char *html=malloc(sz+1);fread(html,1,sz,f);html[sz]=0;respond(fd,200,"text/html",html);free(html);fclose(f);}}
  else respond(fd,404,"text/plain","Not found");
  free(buf);close(fd);
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    srand((unsigned)time(NULL));

    const char *env_port = getenv("PORT");
    int port = env_port ? atoi(env_port) : DEFAULT_PORT;

    if (port < 1 || port > 65535) {
        fprintf(stderr, "Invalid PORT value\n");
        return 1;
    }

    db_init();

    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        perror("socket");
        return 1;
    }

    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = INADDR_ANY;
    a.sin_port = htons((unsigned short)port);

    if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) {
        perror("bind");
        close(s);
        return 1;
    }

    if (listen(s, 20) < 0) {
        perror("listen");
        close(s);
        return 1;
    }

    printf("StayDine C server running on port %d\n", port);
    fflush(stdout);

    while (1) {
        int c = accept(s, NULL, NULL);
        if (c >= 0) {
            serve_client(c);
        } else if (errno != EINTR) {
            perror("accept");
        }
    }

    sqlite3_close(db);
    close(s);
    return 0;
}

