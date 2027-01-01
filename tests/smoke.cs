$Console::logmode = 2;
$pref::VideoFullScreen = false;
$pref::lanOnly = true;
$pref::noIpx = true;
$pref::quickstart = false;
$pref::cdMusic = false;
$pref::sfx2DVolume = 0;
$pref::sfx3DVolume = 0;
Autoload("Core/*.cs");
exec("T1Routes.cs");
T1RList("Hate");
function dataGotBlock(%blockName, %pctDone) {
   $routerLastBlock = %blockName @ " " @ %pctDone;
   $routerBlocks++;
}
function onConnectionError(%sv, %manager, %error) {
   echo("ROUTER_TEST last block " @ $routerBlocks @ " " @ $routerLastBlock @ " mission " @ $ServerMission @ " at " @ getSimTime());
   echo("ROUTER_TEST engine error " @ %error @ " " @ $errorString);
   quit();
}
function routerTestPlay() {
   echo("ROUTER_TEST loader=" @ $LoaderPlugin::T1Router @ " marker=" @ T1RBegin());
   if (!$routerOriginal) {
      echo("ROUTER_TEST menu=" @ T1RStatus());
      T1RBrowser();
   }
   T1RPlay(77);
   schedule("routerTestCheck();", 5);
   schedule("routerTestDone();", 44);
}
function routerTestMenu() {
   if (!$routerOriginal) T1RBrowser(77);
   schedule("routerTestPlay();", 1);
}
function startMainMenuScreen() {
   GuiLoadContentCtrl(MainWindow, "gui/MainMenu.gui");
   if ($routerTestStarted) { echo("ROUTER_TEST returned to menu"); quit(); return; }
   $routerTestStarted = true;
   // This loader starts on local name resolution, after +exec.
   DNet::resolveMasters("localhost:28000");
   schedule("routerTestMenu();", 3);
}
function routerTestCheck() {
   echo("ROUTER_TEST playing=" @ $playingDemo @ " mission=" @ $ServerMission @ " manager=" @ getManagerId());
   echo("ROUTER_TEST playback guard=" @ T1RBegin());
   if (!$routerOriginal) {
      T1RGuide(77);
      echo("ROUTER_TEST inputs=" @ T1RStep());
   }
}
function routerTestDone() {
   echo("ROUTER_TEST done playing=" @ $playingDemo @ " mission=" @ $ServerMission);
   if (!$routerOriginal) {
      echo("ROUTER_TEST after grab=" @ T1RStep());
      echo("ROUTER_TEST carry path=" @ T1RStatus());
   }
   T1RStop();
}
function onPlaybackFinished() {
   echo("ROUTER_TEST end of recording");
   schedule("quit();", 0.2);
}
