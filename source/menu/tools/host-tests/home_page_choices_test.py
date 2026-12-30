#!/usr/bin/env python3
"""Run Settings' actual choices, selection, repeated arrow and try-out code."""
import desk_gate
import os
import subprocess
import tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[2]
src=root/'universal/include/settings'
page=root/'romsel_dsimenutheme/arm9/source/homeGuest'
controls=(src/'settingsControls.inc').read_text()
def part(a,b=None):
    i=controls.index(a)
    return controls[i:controls.index(b,i)] if b else controls[i:]
test=r'''
#include <cassert>
#include <cstdio>
#include "settings/settingsgui.h"
#include "homePageRoom.h"
static int generated=0, wrong=0, snapshots=0, leaves=0;
static bool currentMacroMode=false,lcdSwapped=false;
static int titleDisplayLength=0,currentTheme=0;
static unsigned fresh=0;
static void pageSelect() {}
static void pageBack() {}
static void pageLaunch() {}
static void pageWrong() {++wrong;}
static void pageSwitch(int) {}
static void clearText() {}
static int pageFresh(){return fresh;}
static std::vector<std::string> installed;
static std::string choice;
static std::optional<Option> themes(){
 ++generated;
 return Option("themes","choose",Option::Str(&choice),installed);
}
static int value=1;
static std::optional<Option> location(Option::Int &){
 return Option("location","choose",Option::Int(&value),{"one","two","three"},{1,2,3});
}
void SettingsGUI::swapScreens(){lcdSwapped=!lcdSwapped;}
void SettingsGUI::saveAndExit(int){++leaves;}
void SettingsGUI::setTopText(const std::string &){_topTextLines=1;}
#define STR_(NAME) "Press A"
'''+part('void SettingsGUI::processInputs','static bool wasOptionModified')+part('void SettingsGUI::rotatePage','void SettingsGUI::drawKeep')+part('void SettingsGUI::rotateOption(int')+r'''
int main() {
  HomePageRoom::Names budget;
  int asked=0;
  auto permit=[&](unsigned bytes){++asked;return bytes<=256*1024;};
  for (int i=0; i<625; ++i) {
    auto name=std::string(i%90+1,'a')+" "+std::to_string(i);
    assert(budget.add(name.size(),permit));
    installed.push_back(name);
  }
  assert(asked<64);
  while(budget.add(255,permit)) {}
  auto used=budget.used;
  assert(!budget.add(255,permit) && used==budget.used);
  assert(!budget.add(256,permit) && used==budget.used);
  choice=installed[0];
  int language=1;
  bool show=false;
  SettingsPage options("paper");
  options.option("theme","choose",Option::Nul(themes),{"A"},{0})
         .option("location","choose",Option::Int(&value,location),{"one","two","three"},{1,2,3})
         .option("language","choose",Option::Int(&language),{"one","two"},{1,2}).byList()
         .option("try","visibility",Option::Bool(&show),{"off","on"},{false,true}).tryOut([](){++snapshots;});
  SettingsGUI gui;
  gui.addPage(options);
  gui.show();
  auto press=[&](int k,int x=0,int y=0) { touchPosition t{x,y}; fresh=k; gui.processInputs(k,t); };
  press(KEY_A);assert(generated==1);
  for (int n=0; n<2; ++n) {
    for (unsigned i=1;i<installed.size();++i){press(KEY_DOWN); assert(choice==installed[i]);}
    for (int i=installed.size()-2;i>=0;--i){press(KEY_UP); assert(choice==installed[i]);}
  }
  assert(generated==1);press(KEY_DOWN);press(KEY_A);assert(choice==installed[1]);
  installed.clear();press(KEY_A);assert(generated==2 && wrong==1);
  press(KEY_DOWN);press(KEY_A);press(KEY_DOWN);assert(value==2);press(KEY_B);assert(value==1);
  press(KEY_A);press(KEY_DOWN);press(KEY_A);assert(value==2);
  press(KEY_DOWN);press(KEY_A);press(KEY_DOWN);press(KEY_B);assert(language==1);
  press(KEY_A);press(KEY_DOWN);press(KEY_A);assert(language==2);
  press(KEY_DOWN);press(KEY_A);press(KEY_DOWN);press(KEY_A);
  assert(show && gui.asksToKeep() && snapshots==1);
  press(KEY_A); assert(gui.asksToKeep());
  for (int w=0;w<600;++w) gui.keepTick();
  assert(!show && !gui.asksToKeep() && snapshots==2);
  press(KEY_A);press(KEY_DOWN);press(KEY_A);
  for (int w=0;w<31;++w) gui.keepTick();
  press(KEY_A);assert(show && !gui.asksToKeep());
  press(KEY_TOUCH,123,176); assert(leaves==1);
  printf("625 names, %u charged bytes, one list across 2496 repeats, empty, reject, undo, keep, timeout and pen passed\n",used);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    (d/'nds.h').write_text('''#pragma once
struct touchPosition {int px,py;};
enum { KEY_A=1,KEY_B=2,KEY_X=4,KEY_Y=8,KEY_L=16,KEY_R=32,KEY_UP=64,KEY_DOWN=128,
       KEY_LEFT=256,KEY_RIGHT=512,KEY_TOUCH=1024 };
''')
    (d/'test.cpp').write_text(test)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-DHOME_GUEST_HW','-O1',
                    '-I'+str(d),'-I'+str(root/'universal/include'),'-I'+str(page),'-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all',str(d/'test.cpp'),'-o',str(d/'choices')],check=True)
    subprocess.run([str(d/'choices')],check=True,timeout=30)
