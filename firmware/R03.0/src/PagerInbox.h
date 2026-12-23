#pragma once
// Included inside NHMesh by both the real and simulated radio.
// RAM only. No radio or storage side effects.
static constexpr unsigned InboxSlots=24;
struct Msg { char from[32],text[161]; bool unread; };
static Msg inbox[InboxSlots]{};
static bool pagerRequested=false;
static unsigned unreadCount(){
 unsigned n=0;
 for(unsigned j=0;j<count;++j)n+=inbox[(first+j)%InboxSlots].unread;
 return n;
}
static void add(const char* from,const char* text,bool incoming=true){
 const unsigned i=(first+count)%InboxSlots;
 if(count==InboxSlots)first=(first+1)%InboxSlots;
 else ++count;
 safeText(inbox[i].from,sizeof inbox[i].from,from);
 safeText(inbox[i].text,sizeof inbox[i].text,text);
 inbox[i].unread=incoming;
 inboxIndex=count-1;
 dirty=true;
}
static Msg* message(){return count?&inbox[(first+inboxIndex)%InboxSlots]:nullptr;}
static void oldestUnread(){
 if(!count)return;
 inboxIndex=count-1;
 for(unsigned j=0;j<count;++j)if(inbox[(first+j)%InboxSlots].unread){inboxIndex=j;break;}
}
