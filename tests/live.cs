$Console::logmode = 2;
$pref::VideoFullScreen = false;
$pref::lanOnly = true;
$pref::noIpx = true;
$pref::quickstart = false;
$pref::cdMusic = false;
$pref::sfx2DVolume = 0;
$pref::sfx3DVolume = 0;
$PCFG::Name = "LocalTest";
if (!$routerDX) {
   Autoload("Core/*.cs");
   exec("T1Routes.cs");
}
function startMainMenuScreen() {
   GuiLoadContentCtrl(MainWindow, "gui/MainMenu.gui");
   if ($routerTestStarted) { quit(); return; }
   $routerTestStarted = true;
   DNet::resolveMasters("localhost:28000");
   schedule("routerHost();", 5);
   schedule("quit();", 42);
}
function routerHost() {
   if (!isFunction("T1RPanel")) { echo("ROUTER_TEST missing DLL"); quit(); return; }
   $SinglePlayer = true; // server.cs binds only LOOPBACK
   $Server::HostPublicGame = false;
   $Server::MasterAddressN0 = "";
   $Server::Port = 28171;
   $Server::AutoAssignTeams = true;
   $Server::TourneyMode = false;
   $recordDemo = true;
   for (%i=1; %i<100; %i++) {
      %name = "router" @ %i @ ".rec";
      if (!isFile("recordings/" @ %name) && !isFile("recordings/" @ %name @ ".t1marks")) break;
   }
   if (%i >= 100) { quit(); return; }
   $recorderFileName = "recordings\\" @ %name;
   echo("ROUTER_TEST demo=" @ %name);
   if ($routerDX) createServer("DangerousCrossing", false);
   else createServer("StonehengeLT", false);
}
function routerSpawn() {
   focusServer();
   %cl = Client::getFirst();
   %cl.observerMode = "";
   %team = 0;
   if ($routerDX) %team = 1;
   GameBase::setTeam(%cl, %team);
   if (!isObject(Client::getOwnedObject(%cl))) Game::playerSpawn(%cl, false);
   %p = Client::getOwnedObject(%cl);
   GameBase::setTeam(%p, %team);
   Client::setControlObject(%cl, %p);
   if ($routerDX) GameBase::setPosition(%p, "186.64 -213.47 99");
   else GameBase::setPosition(%p, "239.51 273.54 135");
   GameBase::setRotation(%p, "0 0 0");
   echo("ROUTER_TEST spawn=" @ %p @ " team=" @ Client::getTeam(%cl));
   focusClient();
   if ($routerDX) {
      schedule("routerOpenDX();",0.8);
      return;
   }
   T1RBrowser(77);
   echo("ROUTER_TEST requested=" @ T1RStatus());
   schedule("routerAway();", 1);
}
function routerOpenDX() {
   echo("ROUTER_TEST automatic=" @ T1RStatus());
   // The binds test saves F8 in this same disposable client.
   $routerDXKey = "default";
   if (isFile("config/T1RouterKey.cs")) $routerDXKey = "custom";
   $routerNext = "next";
   $routerPrevious = "previous";
   if (isFile("config/T1RouterCycleKeys.cs")) {
      $routerNext = "customNext";
      $routerPrevious = "customPrevious";
   }
   echo("ROUTER_TEST keys=" @ $routerNext @ " " @ $routerPrevious);
   RouterTestPress($routerDXKey);
   schedule("routerToggleDX();",0.5);
}
function routerToggleDX() {
   RouterTestPress("spawn");
   schedule("routerEnabledDX();",0.5);
}
function routerEnabledDX() {
   echo("ROUTER_TEST enabled=" @ T1RStatus());
   focusServer();
   %p = Client::getOwnedObject(Client::getFirst());
   GameBase::setPosition(%p, "186.64 -233.47 108");
   Item::setVelocity(%p, "0 0 0");
   focusClient();
   schedule("routerPickDX();",0.6);
}
function routerPickDX() {
   echo("ROUTER_TEST dx=" @ T1RStatus());
   RouterTestPress("row");
   schedule("routerCheckDX();",0.6);
}
function routerCheckDX() {
   echo("ROUTER_TEST clicked=" @ T1RStatus());
   RouterTestPress($routerDXKey);
   schedule("RouterTestPress(\"spawn\");",0.4);
   schedule("routerManualDX();",0.8);
}
function routerManualDX() {
   echo("ROUTER_TEST manual=" @ T1RStatus());
   // Still over the button. Do not send another relative pointer move.
   RouterTestPress("click");
   schedule("routerRecordDX();",0.4);
}
function routerRecordDX() {
   T1RBrowser(0);
   RouterTestPress("start");
   schedule("RouterTestPress(\"forward\");",0.25);
   schedule("RouterTestPress(\"release\");",1);
   schedule("routerSaveDX();",1.5);
}
function routerSaveDX() {
   echo("ROUTER_TEST capture=" @ T1RStatus());
   RouterTestPress("save");
   focusServer();
   %p = Client::getOwnedObject(Client::getFirst());
   GameBase::setPosition(%p, "174.63 -210.69 102.57");
   Item::setVelocity(%p, "0 0 0");
   GameBase::setRotation(%p, "0 0 1.570796");
   focusClient();
   schedule("routerTrimDX();",0.4);
}
function routerTrimDX() {
   echo("ROUTER_TEST trimmed=" @ T1RStatus());
   T1RStop();
   schedule("routerReloadDX();",0.4);
}
function routerReloadDX() {
   echo("ROUTER_TEST clear=" @ T1RStatus());
   RouterTestPress($routerDXKey);
   schedule("routerDoneDX();",0.5);
}
function routerDoneDX() {
   echo("ROUTER_TEST reload=" @ T1RStatus());
   focusServer();
   %cl = Client::getFirst();
   %p = Client::getOwnedObject(%cl);
   GameBase::setPosition(%p, "359.07 96.57 137.49");
   Item::setVelocity(%p, "0 0 0");
   GameBase::setTeam(%cl, 0);
   GameBase::setTeam(%p, 0);
   focusClient();
   schedule("routerBE();",0.7);
}
function routerBE() {
   echo("ROUTER_TEST switched=" @ T1RStatus());
   T1RBrowser(0);
   if ($routerNext == "customNext") {
      RouterTestPress("next");
      echo("ROUTER_TEST retired=" @ T1RStatus());
   }
   RouterTestPress($routerNext);
   echo("ROUTER_TEST next=" @ T1RStatus());
   schedule("routerCheckJoin();",0.4);
}
function routerCheckJoin() {
   echo("ROUTER_TEST joined=" @ T1RStatus());
   RouterTestPress($routerNext);
   echo("ROUTER_TEST otherJoin=" @ T1RStatus());
   RouterTestPress($routerPrevious);
   echo("ROUTER_TEST firstJoin=" @ T1RStatus());
   RouterTestPress($routerPrevious);
   echo("ROUTER_TEST previous=" @ T1RStatus());
   RouterTestPress($routerPrevious);
   echo("ROUTER_TEST wrapBack=" @ T1RStatus());
   // Keep the local Player pointer through death without a kill-message RPC.
   // Near-lethal damage alone must leave the recording and guidance active.
   focusServer();
   GameBase::setDamageLevel(Client::getOwnedObject(Client::getFirst()), 0.65);
   focusClient();
   schedule("T1RBegin();",0.25);
   schedule("routerKillDX();",1);
}
function routerKillDX() {
   echo("ROUTER_TEST hurt=" @ T1RStatus());
   routerKillPlayer();
   schedule("routerRespawn();",0.6);
}
function routerKillPlayer() {
   focusServer();
   %cl = Client::getFirst();
   Player::kill(%cl);
   Client::setControlObject(%cl,Client::getObserverCamera(%cl));
   focusClient();
}
function routerRespawn() {
   echo("ROUTER_TEST dead=" @ T1RStatus());
   echo("ROUTER_TEST partial=" @ T1RFinish());
   echo("ROUTER_TEST deadStart=" @ T1RBegin());
   // DX #89 is faster than #90, but belongs to a different spawn 8.7 m away.
   routerPlaceBE("349.875 70.0822 104.892");
   schedule("routerNeighbor();",0.7);
}
function routerPlaceBE(%position) {
   focusServer();
   %cl = Client::getFirst();
   %cl.observerMode = "";
   Game::playerSpawn(%cl, true);
   %p = Client::getOwnedObject(%cl);
   Client::setControlObject(%cl,%p);
   GameBase::setPosition(%p, %position);
   focusClient();
}
function routerNeighbor() {
   echo("ROUTER_TEST neighbor=" @ T1RStatus());
   RouterTestPress($routerNext);
   echo("ROUTER_TEST only=" @ T1RStatus());
   routerKillPlayer();
   schedule("routerShared();",0.6);
}
function routerShared() {
   routerPlaceBE("424.7 131.4 145.8");
   schedule("routerRespawned();",0.7);
}
function routerRespawned() {
   echo("ROUTER_TEST respawn=" @ T1RStatus());
   T1RBrowser(10);
   schedule("routerWrongSide();",0.4);
}
function routerWrongSide() {
   echo("ROUTER_TEST wrongSide=" @ T1RStatus());
   RouterTestPress("spawn");
   schedule("routerDisabledDX();",0.4);
}
function routerDisabledDX() {
   echo("ROUTER_TEST disabled=" @ T1RStatus());
   T1RBrowser(0);
   RouterTestPress($routerNext);
   echo("ROUTER_TEST first=" @ T1RStatus());
   RouterTestPress($routerNext);
   echo("ROUTER_TEST second=" @ T1RStatus());
   routerKillPlayer();
   schedule("routerOtherRoof();",0.6);
}
function routerOtherRoof() {
   // The same two guides start normally from their own roof marker.
   routerPlaceBE("377.94 76.98 137.47");
   schedule("routerOriginalStart();",0.7);
}
function routerOriginalStart() {
   RouterTestPress($routerNext);
   echo("ROUTER_TEST original=" @ T1RStatus());
   RouterTestPress($routerNext);
   echo("ROUTER_TEST fullStart=" @ T1RStatus());
   RouterTestPress($routerNext);
   echo("ROUTER_TEST third=" @ T1RStatus());
   RouterTestPress($routerNext);
   echo("ROUTER_TEST wrap=" @ T1RStatus());
   RouterTestPress($routerPrevious);
   echo("ROUTER_TEST back=" @ T1RStatus());
   T1RBrowser(10);
   T1RWorld("StonehengeLT",0);
   schedule("routerChanged();",0.4);
}
function routerChanged() {
   echo("ROUTER_TEST changed=" @ T1RStatus());
   T1RBrowser(0);
   schedule("quit();",0.3);
}
function routerAway() {
   echo("ROUTER_TEST browser=" @ T1RStatus());
   T1RBrowser(0);
   echo("ROUTER_TEST map=" @ $ServerMission @ " team=" @ Client::getTeam(getManagerId()));
   T1RGuide(1);
   T1RGuide(10);
   echo("ROUTER_TEST rejected=" @ T1RStep());
   T1RGuide(77);
   echo("ROUTER_TEST away=" @ T1RStep());
   T1RBegin();
   T1RCancel();
   T1RFinish();
   T1RBegin();
   schedule("routerTurn();", 1);
}
function routerTurn() {
   echo("ROUTER_TEST world=" @ T1RStatus());
   focusServer();
   %p = Client::getOwnedObject(Client::getFirst());
   echo("ROUTER_TEST pose=" @ GameBase::getPosition(%p) @ " " @ GameBase::getRotation(%p));
   GameBase::setRotation(%p, "0 0 1.570796");
   focusClient();
   schedule("routerPlace();", 1);
}
function routerPlace() {
   echo("ROUTER_TEST turned=" @ T1RStep());
   focusServer();
   %p = Client::getOwnedObject(Client::getFirst());
   GameBase::setPosition(%p, "239.51 293.54 131.424");
   Item::setVelocity(%p, "0 0 0");
   GameBase::setRotation(%p, "0 0 -0.859962");
   focusClient();
   schedule("routerStart();", 1);
}
function routerStart() {
   echo("ROUTER_TEST start=" @ T1RStep());
   T1RFinish();
   schedule("routerMove();", 0.5);
}
function routerMove() {
   T1RBegin();
   focusServer();
   Item::setVelocity(Client::getOwnedObject(Client::getFirst()), "12 10 9");
   focusClient();
   schedule("routerEnd();", 3);
}
function routerEnd() {
   echo("ROUTER_TEST moving=" @ T1RStep());
   echo("ROUTER_TEST path=" @ T1RStatus());
   T1RFinish();
   T1RStop();
   schedule("routerStopped();", 0.3);
}
function routerStopped() {
   echo("ROUTER_TEST stopped=" @ T1RStatus());
   T1RGuide(77);
   T1RGuide(10);
   echo("ROUTER_TEST retained=" @ T1RStatus());
   focusServer();
   %cl = Client::getFirst();
   Player::kill(%cl);
   Client::setControlObject(%cl,Client::getObserverCamera(%cl));
   focusClient();
   schedule("routerTimedDeath();",0.6);
}
function routerTimedDeath() {
   echo("ROUTER_TEST timedDeath=" @ T1RStatus());
   echo("ROUTER_TEST complete");
   schedule("quit();", 1);
}
function routerConnected() { schedule("routerSpawn();", 3); }
Event::Attach(eventConnected, routerConnected);
