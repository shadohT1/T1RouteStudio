$Console::logmode = 2;
$pref::VideoFullScreen = false;
$pref::lanOnly = true;
$pref::noIpx = true;
$pref::quickstart = false;
$pref::cdMusic = false;
$pref::sfx2DVolume = 0;
$pref::sfx3DVolume = 0;
Autoload("Core/*.cs");
Autoload("Modules/*.acs.cs");

// Observe the same binds added to the Options list as the stock picker scripts.
function TestBindings::Observe(%desc, %make, %break)
  after GameBinds::addBindCommand {
   if (%desc == "Route menu" || %desc == "Next route" || %desc == "Previous route" ||
       %desc == "Sky menu" || %desc == "Terrain menu")
      echo("ROUTER_KEY option=" @ %desc @ " " @ $GameBinds::CurrentMapHandle @ " " @ $GameBinds::CurrentMap @ " " @ %make);
}
function TestBindings::Open() {
   if (!isFunction("RouterTestPress") && $testWait++ < 16) {
      schedule("TestBindings::Open();",0.5);
      return;
   }
   echo("ROUTER_KEY ready=" @ $T1Router::Ready @ " pushed=" @ $T1Router::Pushed @ " rows=" @ $T1R::count @ " plugin=" @ isFunction("T1RPanel") @ " test=" @ isFunction("RouterTestPress"));
   if (!isFunction("T1RPanel") || !isFunction("RouterTestPress")) { quit(); return; }
   if (isFile("config/T1RouterKey.cs")) {
      echo("ROUTER_KEY restarted");
      TestBindings::Custom();
      return;
   }
   RouterTestPress("default");
   schedule("TestBindings::Close();",0.6);
}
function TestBindings::Close() {
   echo("ROUTER_KEY default=" @ T1RStatus());
   RouterTestPress("default");
   echo("ROUTER_KEY closed=" @ T1RStatus());
   T1RBrowser(0);
   GuiLoadContentCtrl(MainWindow,"gui/Options.gui");
   schedule("TestBindings::Remap();",0.6);
}
function TestBindings::Remap() {
   echo("ROUTER_KEY options=" @ Control::getId("OptionsGui::actionMap"));
   newActionMap("T1RouteMenu.sae");
   bindCommand(keyboard0, make, "f8", TO, "T1Router::Toggle();");
   newActionMap("T1RouteCycle.sae");
   bindCommand(keyboard0, make, "f11", TO, "T1Router::Next();");
   bindCommand(keyboard0, break, "f11", TO, "T1Router::Release();");
   bindCommand(keyboard0, make, "f12", TO, "T1Router::Previous();");
   bindCommand(keyboard0, break, "f12", TO, "T1Router::Release();");
   GuiLoadContentCtrl(MainWindow,"gui/MainMenu.gui");
   schedule("TestBindings::Saved();",0.5);
}
function TestBindings::Saved() {
   echo("ROUTER_KEY saved=" @ isFile("config/T1RouterKey.cs"));
   TestBindings::Custom();
}
function TestBindings::Custom() {
   RouterTestPress("default");
   echo("ROUTER_KEY retired=" @ T1RStatus());
   RouterTestPress("custom");
   schedule("TestBindings::Done();",0.5);
}
function TestBindings::Done() {
   echo("ROUTER_KEY custom=" @ T1RStatus());
   RouterTestPress("custom");
   echo("ROUTER_KEY end=" @ T1RStatus());
   schedule("quit();",0.3);
}
function TestBindings::Start()
  after startMainMenuScreen {
   DNet::resolveMasters("localhost:28000");
   schedule("TestBindings::Open();",3);
   schedule("quit();",16);
}
