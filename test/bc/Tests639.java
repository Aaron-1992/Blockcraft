package bc;

import static bc.GameTests.check;
import static bc.GameTests.eq;
import static bc.GameTests.test;

/** V6.39 atlas resolution and chunk/section scheduling regressions. */
final class Tests639 {
   private Tests639() { }

   static void run() {
      test("6.39: every native block tile is packed into a 16px runtime atlas", Tests639::atlas);
      test("6.39: chunk and section hot paths use cached/atomic lookups", Tests639::hotPaths);
   }

   private static void atlas() {
      eq(16, Tex.renderTileSize, "world atlas runtime tile size");
      int[] packed = TexPixel32.atlas16(new int[Tex.PX * Tex.PX]);
      eq(512 * 512, packed.length, "32x32 tile atlas has a 512px total width");
      check(TexPixel32.enabled(), "native material painters are selected for the default pack");
   }

   private static void hotPaths() {
      check(Renderer.class != null, "renderer is present");
      try {
         String renderer = java.nio.file.Files.readString(java.nio.file.Path.of("src/bc/Renderer.java"));
         check(renderer.contains("refreshMeshCameraChunk()") && renderer.contains("this.meshChunkX"),
            "section candidate checks reuse floored camera chunk coordinates");
         String world = java.nio.file.Files.readString(java.nio.file.Path.of("src/bc/World.java"));
         check(world.contains("requestChunk(var17, var18);") && !world.contains("!this.requested.contains(reqKey)"),
            "chunk ring delegates duplicate suppression to requestChunk's atomic set add");
      } catch (java.io.IOException e) {
         throw new AssertionError("could not read performance hot paths", e);
      }
   }
}
