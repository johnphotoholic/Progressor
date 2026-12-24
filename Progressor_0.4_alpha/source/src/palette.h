// SPDX-License-Identifier: MIT
// The CHORDS page: its 92 chords for a style, key and scale, and which are likely to come next. Unchanged since 0.3.
#pragma once
#include "harmony.h"
#include "stat_models.h"

constexpr int NC=92;
constexpr const char* moods[]={"BALANCED","CINEMA","LOVE","DRAMA","HORROR","GAME","POP DATA","ROCK DATA","COUNTRY","60S POP","MAJ DATA","MIN DATA"};
constexpr const char* modes[]={"MAJOR","MINOR","DORIAN","PHRYGIAN","LYDIAN","MIXOLYD","LOCRIAN","HARM MIN"};
constexpr bool minorMode[]={false,true,true,true,false,false,true,true};
constexpr int scales[][7]={{0,2,4,5,7,9,11},{0,2,3,5,7,8,10},{0,2,3,5,7,9,10},{0,1,3,5,7,8,10},{0,2,4,6,7,9,11},{0,2,4,5,7,9,10},{0,1,3,5,6,8,10},{0,2,3,5,7,8,11}};
inline int pitch(const int* s,int i){return s[mod(i,7)]+12*(i/7);}
// Statistical styles contain only aggregate frequencies, not ready-made songs.
// All 60 chord types are offered. Bank A presents the selected scale's seven
// triads and their inversions, plus two high-prior borrowed chord options.
inline int relativeChord(Chord c,int tonic){
 if(c.n<3)return -1;
 int mask=0;for(int i=0;i<c.n;++i)mask|=1<<mod(c.notes[i]-c.root,12);
 const bool m=mask&8,M=mask&16,f=mask&128,d=mask&64,a=mask&256,sus=mask&(4|32);
 int quality=-1;
 if(m&&!M&&d&&!f)quality=2;else if(M&&!m&&a&&!f)quality=3;
 else if(M&&!m&&f)quality=0;else if(m&&!M&&f)quality=1;
 else if(!m&&!M&&f&&sus)quality=4;
 return quality<0?-1:mod(c.root-tonic,12)*5+quality;
}
inline Chord statChord(int id,int tonic,int duration,int inversion=0){
 const int intervals[5][3]={{0,4,7},{0,3,7},{0,3,6},{0,4,8},{0,5,7}};
 Chord c;int base=48+tonic+id/5;c.n=3;c.root=mod(base,12);c.family=id%5==4?3:0;c.length=duration;
 for(int i=0;i<3;++i)c.notes[i]=base+intervals[id%5][i];
 if(inversion==1){c.notes[0]+=12;std::sort(c.notes,c.notes+3);}
 return c;
}
inline Chord statCandidate(int p,int mood,int tonic,int mode,int duration){
 int model=mood-6;const auto& ids=kPaletteOrder[model][mode];
 // Stable order within a chosen style and mode. Scale-fitting chords
 // precede borrowed chords. No search or sort in the audio thread.
 if(p<14){int d=p%7;const int* s=scales[mode];Chord c;c.n=3;c.root=mod(tonic+s[d],12);c.length=duration;
  for(int k=0;k<3;++k)c.notes[k]=48+tonic+pitch(s,d+2*k);
  if(p>=7){c.notes[0]+=12;std::sort(c.notes,c.notes+3);}return c;}
 if(p<16)return statChord(kBorrowedTop[model][mode][p-14],tonic,duration);
 if(p<76)return statChord(ids[p-16],tonic,duration);
 return statChord(ids[p-76],tonic,duration,1);
}
inline int statProbability(Chord previous,Chord next,int mood,int tonic){
 if(mood<6||mood>11)return -1;
 int target=relativeChord(next,tonic);if(target<0)return -1;
 int from=previous.n?relativeChord(previous,tonic)+1:0;
 if(previous.n&&from==0)return -1;
 return kModels[mood-6][from][target];
}
inline Chord candidate(int p,int mood,int tonic,int mode,int duration){
 if(mood>=6&&mood<=11)return statCandidate(p,mood,tonic,mode,duration);
 // Bank families: 16 per bank. User chooses every chord; no progression is generated.
 // Style changes which interval structures inhabit the stable positions.
 constexpr int familyOrder[6][6]={{0,1,4,2,3,5},{4,1,3,0,5,2},{1,4,5,0,2,3},{1,3,0,4,5,2},{3,2,1,0,4,5},{0,2,4,1,3,5}};
 int bank=p/16,slot=p%16,d=slot%7;
 int family=familyOrder[mood][bank%6];
 int voicing=slot<7?0:slot<14?1:2;
 if(slot>=14){d=slot==14?0:4;family=familyOrder[mood][(bank+1)%6];}
 const int* s=scales[mode];int base=48+tonic+pitch(s,d);
 Chord c;c.length=duration;c.root=mod(base,12);c.family=family;
 const int f[6][5]={{0,2,4,-1,-1},{0,2,4,6,-1},{0,1,4,-1,-1},{0,3,4,-1,-1},{0,2,4,8,-1},{0,2,4,5,-1}};
 for(int v:f[family])if(v>=0)c.notes[c.n++]=base+pitch(s,d+v)-pitch(s,d);
 if(voicing==1){c.notes[0]+=12;std::sort(c.notes,c.notes+c.n);}
 if(voicing==2){c.notes[0]-=12;std::sort(c.notes,c.notes+c.n);}
 return c;
}
inline int score(Chord a,Chord b,int mood,int tonic){
 if(!a.n)return b.root==tonic?90:40;
 int am=0,bm=0;for(int i=0;i<a.n;++i)am|=1<<(a.notes[i]%12);for(int i=0;i<b.n;++i)bm|=1<<(b.notes[i]%12);
 int common=__builtin_popcount(unsigned(am&bm));int move=mod(b.root-a.root,12);
 int val=15+common*13+(move==5||move==7?24:move==2||move==10?16:8);
 if(b.root==tonic)val+=12;
 if(b.root==a.root)val-=13;
 if(mood==4){if(move==1||move==6||move==11)val+=20;if(b.family==1||b.family==3)val+=8;}
 if(mood==2&&b.family==1)val+=7;
 if(mood==1&&(b.family==4||b.family==1))val+=10;
 return std::clamp(val,10,100);
}
