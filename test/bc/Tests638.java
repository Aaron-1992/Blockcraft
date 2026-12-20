package bc;

import static bc.GameTests.check;
import static bc.GameTests.eq;
import static bc.GameTests.test;

import java.io.File;
import java.nio.file.Files;
import java.util.Properties;

/** V6.38 climate plus V6.40 wind-removal regression coverage. */
final class Tests638 {
   private Tests638() {
   }

   static void run() {
      test("6.38: seasons cycle and blend on the world clock", Tests638::seasons);
      test("6.38: climate settings survive world save/load", Tests638::persistence);
      test("6.38: islands are selectable, chunk-sized and surrounded by ocean", Tests638::islands);
      test("6.40: new worlds get deterministic mountain ranges, plateaus, canyons and volcanoes", Tests638::landforms);
      test("6.40: standalone world wind, HUD and render effects are removed", Tests638::windRemoved);
      test("6.38: classic menus, climate controls and release wiring", Tests638::wiring);
   }

   static void seasons() {
      eq(Seasons.SPRING, Seasons.index(0L, 8), "year begins in spring");
      eq(Seasons.SUMMER, Seasons.index(8L * Seasons.DAY, 8), "summer begins after one season");
      eq(Seasons.AUTUMN, Seasons.index(16L * Seasons.DAY, 8), "autumn follows summer");
      eq(Seasons.WINTER, Seasons.index(24L * Seasons.DAY, 8), "winter follows autumn");
      eq(Seasons.SPRING, Seasons.index(32L * Seasons.DAY, 8), "the year wraps");
      check(Seasons.growth(Seasons.SUMMER) > Seasons.growth(Seasons.WINTER), "summer crops grow faster than winter crops");
      check(Seasons.precipitation(1, Biomes.PLAINS, 64, 24L * Seasons.DAY, 8, true) == 2,
         "an ordinary biome gets snow in winter");
      check(Seasons.label(0L, 8).startsWith("Spring"), "the HUD can label the current season");
   }

   static void persistence() {
      WorldSettings source = new WorldSettings();
      source.seasons = false;
      source.seasonDays = 16;
      Properties saved = new Properties();
      source.save(saved);
      WorldSettings loaded = WorldSettings.load(saved);
      check(!loaded.seasons, "season switch is saved");
      eq(16, loaded.seasonDays, "season length is saved");
      WorldSettings copied = source.copy();
   }

   static void islands() {
      int[] types = new int[]{WorldSettings.ISLAND_SMALL, WorldSettings.ISLAND_MEDIUM, WorldSettings.ISLAND_BIG};
      int[] widths = new int[]{256, 512, 1028};
      for (int i = 0; i < types.length; i++) {
         boolean selectable = false;
         for (int type : WorldSettings.TYPE_ORDER) selectable |= type == types[i];
         check(selectable, "island type is in the world-creation cycle");
         WorldSettings settings = new WorldSettings();
         settings.type = types[i];
         Gen generator = Dim.makeGen(Dim.OVERWORLD, 87123L, settings);
         check(generator instanceof IslandGen, "world type selects IslandGen");
         IslandGen island = (IslandGen)generator;
         eq(widths[i], island.widthChunks(), "nominal island width in chunks");
         Gen.Col ocean = island.column(widths[i] * 32, 0);
         check(ocean.h < settings.sea() && Biomes.ocean(ocean.biome), "outside the island is ocean");
         check(WorldSettings.TYPE_INFO[types[i]].contains("chunks across"), "island size is explained in the UI");
      }
   }

   static void landforms() {
      WorldSettings legacy = new WorldSettings();
      legacy.terrainVer = 3;
      WorldSettings fresh = legacy.copy();
      fresh.terrainVer = 4;
      TerraGen oldGen = new TerraGen(20261107L, legacy);
      TerraGen newGen = new TerraGen(20261107L, fresh);
      TerraGen sameGen = new TerraGen(20261107L, fresh.copy());
      int changed = 0, ranges = 0, plateaus = 0, canyons = 0;
      boolean repeatable = true;
      TerraGen.Cl a = new TerraGen.Cl(), b = new TerraGen.Cl(), c = new TerraGen.Cl();
      for (int x = -4000; x <= 4000; x += 160) for (int z = -4000; z <= 4000; z += 160) {
         oldGen.sample(x, z, a);
         newGen.sample(x, z, b);
         sameGen.sample(x, z, c);
         if (a.h != b.h) changed++;
         if (b.range > 0.15) ranges++;
         if (b.plateau > 0.15) plateaus++;
         if (b.canyon > 0.15) canyons++;
         repeatable &= b.h == c.h;
      }
      check(repeatable, "same seed/version gives the same landform height");
      check(changed > 20, "the V6.40 surface differs from the previous terrain version at many columns");
      check(ranges > 10 && plateaus > 10 && canyons > 3,
         "mountain ranges, broad plateaus and incised canyons occur across the sampled region");
      java.util.Random random = new java.util.Random(639L);
      boolean peak = false, caldera = false;
      for (int i = 0; i < 12000 && !(peak && caldera); i++) {
         int x = random.nextInt(30000) - 15000, z = random.nextInt(30000) - 15000;
         double v = newGen.volcanoProfile(x, z);
         peak |= v > 10.0;
         caldera |= v < -1.0;
      }
      check(peak && caldera, "deterministic volcanic cones and caldera bowls are present");
   }

   static void windRemoved() throws Exception {
      String world = new String(Files.readAllBytes(new File("src/bc/World.java").toPath()), "UTF-8");
      check(!world.contains("public final Wind wind") && !world.contains("new Wind("),
         "worlds no longer create a wind field");
      String body = new String(Files.readAllBytes(new File("src/bc/BodyTemp.java").toPath()), "UTF-8");
      check(!body.contains("windPush") && !body.contains("wind chill"),
         "wind chill and player push are removed");
      String shader = new String(Files.readAllBytes(new File("src/bc/ShaderSrc.java").toPath()), "UTF-8");
      check(!shader.contains("uniform vec3 wind") && !shader.contains("wind.x"),
         "foliage has no directional wind sway");
      String fx = new String(Files.readAllBytes(new File("src/bc/WeatherFx.java").toPath()), "UTF-8");
      check(!fx.contains("drawWindStreaks") && !fx.contains("windShear") && !fx.contains("topShiftX"),
         "weather renders without wind streaks or slanted rain");
      String screens = new String(Files.readAllBytes(new File("src/bc/Screens.java").toPath()), "UTF-8");
      check(!screens.contains("Wind Strength") && !screens.contains("Wind: "),
         "wind settings are removed from the UI");
   }

   static void wiring() throws Exception {
      eq("6.40", Game.VERSION_STR, "game version");
      eq("6.40", new String(Files.readAllBytes(new File("ci/release-trigger.txt").toPath()), "UTF-8").trim(), "release trigger");
      String game = new String(Files.readAllBytes(new File("src/bc/Game.java").toPath()), "UTF-8");
      for (String name : new String[]{"title", "worlds", "multiplayer", "newWorld", "options", "pause"}) {
         check(game.contains("Screens." + name + "(this)"), "classic UI route for " + name);
      }
      String screens = new String(Files.readAllBytes(new File("src/bc/Screens.java").toPath()), "UTF-8");
      check(screens.contains("Four Seasons") && screens.contains("Climate HUD") && screens.contains("Season Length"),
         "season, length and climate HUD controls are present");
      check(screens.contains("ui.preview.update"), "live Create New World map preview remains");
   }
}
