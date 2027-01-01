// LastHope loads Modules/*.acs.cs after the player's config. Keep the shortcut
// on its own map so it works in the main menu, on a server and in a demo.
function T1Router::Panel(%id) {
   if (isFunction("T1RBrowser")) {
      T1RBrowser(%id);
      return;
   }
   // Personal recording and browsing work without an imported demo catalog.
   %team = -1;
   if (!$PlayingDemo && isObject(2048)) %team = Client::getTeam(getManagerId());
   T1RPanel(%id, $ServerMission, %team);
}
function T1Router::Toggle() {
   if (isFunction("T1RPanel"))
      T1Router::Panel();
   else
      $T1Router::Pending = !$T1Router::Pending;
}

// Consume key-up as well. Stock playMap binds G-up to grenade release.
function T1Router::Release() {}

// xLoader can finish a few seconds after the main menu appears.
function T1Router::Loaded() {
   T1Router::Sync();
   if ($T1Router::Pending && isFunction("T1RPanel")) T1Router::Panel();
   $T1Router::Pending = false;
}
function T1Router::Sync() {
   if (!isFunction("T1RWorld")) return;
   %team = -1;
   if (!$PlayingDemo && isObject(2048)) %team = Client::getTeam(getManagerId());
   if (T1RWorld($ServerMission, %team)) {
      if (isFunction("T1RRows")) T1RRows();
      else if (isFunction("T1RResetRows")) T1RResetRows();
   }
}
function T1Router::TeamChanged(%client, %team) {
   if (!$PlayingDemo && %client == getManagerId() && isFunction("T1RWorld")) {
      if (T1RWorld($ServerMission, %team) && isFunction("T1RRows")) T1RRows();
   }
}
function T1Router::Begin() {
   T1Router::Sync();
   T1RBegin();
}
function T1Router::Next() {
   if (!isFunction("T1RNext") || $PlayingDemo || !isObject(2048)) return;
   T1Router::Sync();
   T1RNext();
}
function T1Router::Previous() {
   if (!isFunction("T1RPrevious") || $PlayingDemo || !isObject(2048)) return;
   T1Router::Sync();
   T1RPrevious();
}
function T1Router::Connected() {
   T1Router::Sync();
   T1Router::Push();
}
function T1Router::Died(%victim) {
   if (!$PlayingDemo && %victim == getManagerId() && isFunction("T1RLife"))
      T1RLife("death");
}
function T1Router::Joined() {
   if (isFunction("T1RLife")) T1RLife("join");
}

function T1Router::BindInit()
  after GameBinds::Init {
   %handle = $GameBinds::CurrentMapHandle;
   %map = $GameBinds::CurrentMap;
   $GameBinds::CurrentMapHandle = GameBinds::GetActionMap2("actionMap.sae");
   $GameBinds::CurrentMap = "T1RouteMenu.sae";
   GameBinds::addBindCommand("Route menu", "T1Router::Toggle();");
   $GameBinds::CurrentMap = "T1RouteCycle.sae";
   GameBinds::addBindCommand("Next route", "T1Router::Next();", "T1Router::Release();");
   GameBinds::addBindCommand("Previous route", "T1Router::Previous();", "T1Router::Release();");
   $GameBinds::CurrentMap = "T1RouteRecord.sae";
   GameBinds::addBindCommand("Route recording start", "T1Router::Begin();", "T1Router::Release();");
   GameBinds::addBindCommand("Route recording save", "T1RFinish();", "T1Router::Release();");
   GameBinds::addBindCommand("Route recording cancel", "T1RCancel();", "T1Router::Release();");
   $GameBinds::CurrentMapHandle = %handle;
   $GameBinds::CurrentMap = %map;
}

function T1Router::Push() {
   if ($T1Router::Pushed) {
      popActionMap("T1RouteMenu.sae");
      popActionMap("T1RouteCycle.sae");
      popActionMap("T1RouteRecord.sae");
   }
   pushActionMap("T1RouteRecord.sae");
   pushActionMap("T1RouteCycle.sae");
   pushActionMap("T1RouteMenu.sae");
   $T1Router::Pushed = true;
}

function T1Router::Menu()
  after startMainMenuScreen {
   T1Router::Push();
}

function T1Router::Options()
  after OptionsGui::onOpen {
   if ($T1Router::Pushed) popActionMap("T1RouteMenu.sae");
   if ($T1Router::Pushed) popActionMap("T1RouteCycle.sae");
   if ($T1Router::Pushed) popActionMap("T1RouteRecord.sae");
   $T1Router::Pushed = false;
}

function T1Router::SaveKey()
  after OptionsGui::onClose {
   saveActionMap("config/T1RouterKey.cs", "T1RouteMenu.sae");
   saveActionMap("config/T1RouterCycleKeys.cs", "T1RouteCycle.sae");
   saveActionMap("config/T1RouterRecordKeys.cs", "T1RouteRecord.sae");
   T1Router::Push();
}

function T1Router::Leave() {
   $T1Router::Pending = false;
   if (isFunction("T1RPanel")) T1Router::Panel(0);
   if (isFunction("T1RStop")) T1RStop();
   else if (isFunction("T1RClear")) T1RClear();
   if (isFunction("T1RLife")) T1RLife("leave");
}

if (!$T1Router::Ready) {
   if (isFile("config/T1Routes.cs")) exec("T1Routes.cs");
   if (isFile("config/T1RouterKey.cs"))
      exec("T1RouterKey.cs");
   else {
      newActionMap("T1RouteMenu.sae");
      bindCommand(keyboard0, make, alt, "r", TO, "T1Router::Toggle();");
   }
   // Existing menu and recording maps must keep their saved bindings.
   if (isFile("config/T1RouterCycleKeys.cs"))
      exec("T1RouterCycleKeys.cs");
   else {
      newActionMap("T1RouteCycle.sae");
      bindCommand(keyboard0, make, "period", TO, "T1Router::Next();");
      bindCommand(keyboard0, break, "period", TO, "T1Router::Release();");
      bindCommand(keyboard0, make, "comma", TO, "T1Router::Previous();");
      bindCommand(keyboard0, break, "comma", TO, "T1Router::Release();");
   }
   if (isFile("config/T1RouterRecordKeys.cs"))
      exec("T1RouterRecordKeys.cs");
   else {
      newActionMap("T1RouteRecord.sae");
      bindCommand(keyboard0, make, alt, "g", TO, "T1Router::Begin();");
      bindCommand(keyboard0, break, alt, "g", TO, "T1Router::Release();");
      bindCommand(keyboard0, make, alt, "h", TO, "T1RFinish();");
      bindCommand(keyboard0, break, alt, "h", TO, "T1Router::Release();");
   }
   Event::Attach(eventConnectionAccepted, T1Router::Joined);
   Event::Attach(eventConnected, T1Router::Connected);
   Event::Attach(eventClientDied, T1Router::Died);
   Event::Attach(eventMissionInfo, T1Router::Sync);
   Event::Attach(eventClientChangeTeam, T1Router::TeamChanged);
   Event::Attach(eventLeaveServer, T1Router::Leave);
   Event::Attach(eventPluginsLoaded, T1Router::Loaded);
   $T1Router::Ready = true;
}
