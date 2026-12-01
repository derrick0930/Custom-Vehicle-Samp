Taruh file .dff, .txd dan .ifp (opsional) di folder ini, contoh infernus_red.dff dan infernus_red.txd.
Daftarkan di gamemode: CVS_AddModel(20001, 411, "infernus_red.dff", "infernus_red.txd");
Animasi custom (opsional, format ANP3): CVS_SetModelAnim(20001, "infernus_red.ifp");

Alternatif: buat folder per model bernama ID custom, misalnya models/20001/, isi dengan model.ini, .dff, .txd dan .ifp,
lalu panggil CVS_LoadModels() sebelum CVS_Start(). Lihat README.md untuk format model.ini.
Nama file harus unik di semua model.