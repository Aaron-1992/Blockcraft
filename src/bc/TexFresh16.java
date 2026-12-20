package bc;

/** Original utility-block art painted on the shipped 16x16 grid. These are not
 * reductions of the 32px review painters; the runtime atlas receives these exact pixels. */
final class TexFresh16 {
   private TexFresh16() { }

   static boolean handles(int id) {
      return id == 37 || id == 38 || id == 39 || id == 40 || id == 41 || id == 42 || id == 220;
   }

   static int[] tile(int id) {
      return switch (id) {
         case 37 -> craftTop();
         case 38 -> craftSide();
         case 39 -> furnace(false, 0);
         case 40 -> furnace(true, 0);
         case 41 -> chestTop();
         case 42 -> chestSide();
         case 220 -> bookshelf();
         default -> null;
      };
   }

   static int[] frame16(int id, int frame) {
      if (id == 40) return furnace(true, frame);
      return tile(id);
   }

   static int[] frame32(int id, int frame) {
      int[] a = frame16(id, frame);
      if (a == null) return null;
      int[] b = new int[1024];
      for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) b[y * 32 + x] = a[(y / 2) * 16 + x / 2];
      return b;
   }

   static void install(int[] atlas) {
      if (atlas == null) return;
      for (int id : new int[]{37, 38, 39, 40, 41, 42, 220}) {
         int[] p = tile(id);
         for (int y = 0; y < 16; y++) System.arraycopy(p, y * 16, atlas, (Tex.ty(id) + y) * Tex.PX + Tex.tx(id), 16);
      }
   }

   private static int n(int x, int y, int seed) {
      int h = x * 0x1f123bb5 + y * 0x5f356495 + seed * 0x6c8e9cf5;
      h ^= h >>> 15; h *= 0x2c1b3c6d; h ^= h >>> 12; h *= 0x297a2d39; h ^= h >>> 15;
      return h & 255;
   }

   private static int rgb(int r, int g, int b) { return 0xff000000 | r << 16 | g << 8 | b; }
   private static int tone(int c, int d) { return rgb(clamp((c >> 16 & 255) + d), clamp((c >> 8 & 255) + d), clamp((c & 255) + d)); }
   private static int clamp(int v) { return Math.max(0, Math.min(255, v)); }

   private static int[] chestTop() {
      int[] p = new int[256];
      int[] wood = {0xff80502a, 0xff986136, 0xffae7441, 0xff704322, 0xffc18a50, 0xff59371f};
      for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
         int v = n(x / 2, y, 41);
         int c = (x == 0 || x == 15 || y == 0 || y == 15) ? 0xff402819 : wood[(v >>> 5) % wood.length];
         if (x == 5 || x == 10) c = tone(c, -20);
         if (y == 4 || y == 11) c = tone(c, -24);
         if (y == 1 || y == 14) c = tone(c, 18);
         if ((x == 2 || x == 13) && (y == 2 || y == 13)) c = 0xffe3bf67;
         if ((x == 7 || x == 8) && y >= 6 && y <= 9) c = (y == 6 || y == 9) ? 0xffe4c66c : 0xff9b6e2b;
         if ((x == 7 && y == 7) || (x == 8 && y == 8)) c = 0xffffe79d;
         p[y * 16 + x] = c;
      }
      return p;
   }

   private static int[] chestSide() {
      int[] p = new int[256];
      for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
         int v = n(x, y / 2, 42);
         int c = new int[]{0xff80502a, 0xff986136, 0xffae7441, 0xff704322, 0xffc18a50}[(v >>> 5) % 5];
         if (x == 0 || x == 15 || y == 0 || y == 15) c = 0xff402819;
         else if (y == 4) c = 0xff513019;
         else if (y == 5) c = 0xffd19a52;
         else if (y == 6 || y == 12) c = 0xff59371f;
         else if (y == 7 || y == 11) c = 0xffb88a4e;
         if ((x == 7 || x == 8) && y >= 5 && y <= 10) c = y == 5 || y == 10 ? 0xffe4c66c : 0xff997133;
         if ((x == 7 || x == 8) && y == 7) c = 0xffffe69a;
         p[y * 16 + x] = c;
      }
      return p;
   }

   private static int[] craftTop() {
      int[] p = new int[256];
      int[] tool = {0xff48301f, 0xffbb9b5c, 0xff65817c, 0xffd9c691, 0xff795338};
      for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
         int c = tone(0xff966338, (n(x, y, 37) >>> 5) * 3 - 10);
         if (x == 0 || x == 15 || y == 0 || y == 15) c = 0xff48301f;
         if (x == 4 || x == 8 || x == 12 || y == 4 || y == 8 || y == 12) c = tone(c, -35);
         if ((x == y || x + y == 15) && x >= 6 && x <= 9) c = 0xffe4d6a9;
         if (x >= 2 && x <= 5 && y >= 2 && y <= 5 || x >= 10 && x <= 13 && y >= 2 && y <= 5
            || x >= 2 && x <= 5 && y >= 10 && y <= 13 || x >= 10 && x <= 13 && y >= 10 && y <= 13)
            c = tool[(x * 3 + y * 5) % tool.length];
         p[y * 16 + x] = c;
      }
      return p;
   }

   private static int[] craftSide() {
      int[] p = new int[256];
      for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
         int c = tone(0xff966338, (n(x, y / 3, 38) >>> 5) * 3 - 10);
         if (x == 0 || x == 15 || y == 0 || y == 15) c = 0xff48301f;
         if (y == 3 || y == 12) c = 0xffc18b4e;
         if (y == 4 || y == 11) c = 0xff58371e;
         if (x == 3 || x == 12) c = tone(c, -20);
         if ((x == 2 || x == 13) && (y == 2 || y == 13)) c = 0xffe2bf67;
         p[y * 16 + x] = c;
      }
      return p;
   }

   private static int[] furnace(boolean lit, int frame) {
      frame = Math.floorMod(frame, 16);
      int[] p = new int[256];
      int[] stone = {0xff777b79, 0xff898b86, 0xff686d6b, 0xff9a9a91, 0xff5d6260, 0xff555b59};
      for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
         int v = n(x / 3, y / 3, 765);
         int c = tone(stone[(v >>> 5) % stone.length], (v & 15) - 7);
         if (y % 5 == 0 || x % 6 == 0) c = tone(c, -20);
         if (x >= 3 && x <= 12 && y >= 4 && y <= 13) {
            int d = Math.min(Math.min(x - 3, 12 - x), Math.min(y - 4, 13 - y));
            c = d == 0 ? 0xff343a38 : d == 1 ? 0xff171b1a : 0xff080b0a;
            if (lit && y >= 8 && y <= 12 && x >= 5 && x <= 10) {
               int flame = Math.floorMod(x * 3 + y * 5 + frame, 5);
               if ((x + y + frame) % 4 != 0) c = new int[]{0xffffd54d, 0xffe75b19, 0xff9d2411, 0xffffa42a, 0xffff8d22}[flame];
            }
         }
         if (x == 0 || y == 0 || x == 15 || y == 15) c = 0xff454a48;
         p[y * 16 + x] = c;
      }
      for (int x = 4; x <= 11; x += 3) p[2 * 16 + x] = 0xff303434;
      return p;
   }

   private static int[] bookshelf() {
      int[] p = new int[256];
      int[] covers = {0xff88372f, 0xff315b75, 0xffb28a39, 0xff526847, 0xff683d72, 0xffc0b69a};
      for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
         int c = tone(0xff916039, (n(x, y, 220) >>> 5) * 2 - 5);
         if (y < 2 || y > 13) c = y < 2 ? 0xffbd8a51 : 0xff60401f;
         else if (x == 0 || x == 15) c = 0xff54371f;
         else if (y == 7 || y == 8) c = 0xff4c311b;
         else {
            int book = (x - 1) / 3, bx = (x - 1) % 3;
            if (bx == 0) c = 0xff3c2b1f;
            else if (bx == 2) c = tone(covers[(book + y / 3) % covers.length], (n(x, y, book) % 21) - 10);
            else if (y % 5 == 0) c = 0xffe2c979;
            else c = tone(covers[(book + y / 3) % covers.length], (n(x, y, 221) % 17) - 8);
         }
         p[y * 16 + x] = c;
      }
      return p;
   }
}
