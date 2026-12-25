# V4 motoru: duyulurluk ölçümü

25 Aralık 2026. Üreten program: `synths/SynthV4/Tests/Audibility.cpp`. Fark, yalnızca duyulur bölgelerdeki ortalama log-mel farkı (dB).

**Sonuç:** 47 parametrenin hepsi en az bir seste çeyrek turda 1 dB'den fazla değişim yapıyor, çıkarılacak parametre yok. Her seste aynı işi yapan çift de yok (en benzer çift `env1_decay` ile `env1_sustain`, en düşük benzerlik 0,61).

**Dikkat:** `reverb_tone` ve `env2_release` en az duyulan ikili. `env2_release` ancak ENV1 release uzunsa duyulur.

## Knob basina degisim

Knob'un ceyrek turu (secimlerde bir sonraki secenek) sesi kac dB degistiriyor. 30 hazir ses ve 2 olcum sesi.

| Parametre | En duyulur oldugu ses | O seste ortalama | O seste en zayif adim | Duyuldugu ses sayisi |
|---|---|---|---|---|
| osc_a_table | Sub Round | 16.0 | 8.9 | 30 |
| osc_a_position | Night Air | 10.6 | 7.0 | 30 |
| osc_a_warp_type | FM Chime | 9.6 | 6.8 | 6 |
| osc_a_warp_amt | Robot Talk | 7.2 | 5.6 | 6 |
| osc_a_coarse | Dew Drops | 20.4 | 18.2 | 30 |
| osc_a_fine | Crystal Bell | 5.9 | 4.4 | 27 |
| osc_a_unison | FM Growl | 4.6 | 2.7 | 30 |
| osc_a_level | FM Growl | 11.6 | 8.8 | 31 |
| osc_b_table | (yalniz osc B) | 8.2 | 2.3 | 18 |
| osc_b_position | (yalniz osc B) | 7.7 | 2.6 | 14 |
| osc_b_warp_type | (yalniz osc B) | 2.9 | 0.5 | 4 |
| osc_b_warp_amt | (yalniz osc B) | 5.1 | 3.4 | 4 |
| osc_b_coarse | Electric Tine | 10.4 | 7.9 | 18 |
| osc_b_fine | Electric Tine | 3.9 | 3.5 | 15 |
| osc_b_unison | PWM Strings | 3.1 | 2.6 | 12 |
| osc_b_level | (yalniz osc B) | 11.5 | 8.5 | 32 |
| noise_color | Wind Tunnel | 4.6 | 1.1 | 2 |
| noise_level | Wind Tunnel | 7.5 | 0.0 | 32 |
| filter_type | Acid Line | 15.3 | 7.4 | 32 |
| filter_cutoff | Acid Line | 17.8 | 8.2 | 30 |
| filter_resonance | Nylon Pluck | 2.4 | 1.3 | 30 |
| filter_drive | FM Growl | 4.5 | 3.5 | 26 |
| filter_keytrack | Acid Line | 9.0 | 7.8 | 15 |
| env1_attack | Wood Tick | 8.2 | 1.4 | 32 |
| env1_decay | Laser Fall | 8.6 | 4.1 | 16 |
| env1_sustain | Square Knock | 7.7 | 2.3 | 26 |
| env1_release | Reese Dark | 3.9 | 0.2 | 27 |
| env2_attack | Acid Line | 9.8 | 1.1 | 17 |
| env2_decay | Laser Fall | 7.2 | 4.1 | 14 |
| env2_sustain | Laser Fall | 9.6 | 5.6 | 14 |
| env2_release | (uzun release) | 2.1 | 0.1 | 2 |
| env2_target | (uzun release) | 11.5 | 0.0 | 18 |
| env2_amount | (uzun release) | 11.1 | 9.2 | 21 |
| lfo1_rate | Wind Tunnel | 6.9 | 4.0 | 12 |
| lfo1_shape | Wind Tunnel | 4.1 | 0.8 | 12 |
| lfo1_amount | Digital Edge | 10.3 | 7.7 | 32 |
| lfo1_target | Robot Talk | 6.6 | 5.8 | 13 |
| lfo2_rate | Night Air | 6.0 | 3.6 | 4 |
| lfo2_shape | Robot Talk | 5.4 | 2.5 | 4 |
| lfo2_amount | Acid Line | 8.6 | 3.6 | 30 |
| lfo2_target | Robot Talk | 7.4 | 5.9 | 5 |
| delay_time | Dew Drops | 6.7 | 5.8 | 10 |
| delay_feedback | Robot Talk | 1.9 | 1.3 | 6 |
| delay_mix | Acid Line | 6.3 | 1.9 | 32 |
| reverb_decay | Nylon Pluck | 3.1 | 1.6 | 18 |
| reverb_tone | Laser Fall | 1.6 | 0.4 | 18 |
| reverb_mix | Acid Line | 4.7 | 0.6 | 32 |

## Birbirine en cok benzeyen ciftler

1,00 = ses tam ayni yonde degisiyor. "En dusuk" 1'e yakinsa cift her seste ayni isi yapiyor demektir.

| Cift | Ortalama | En dusuk | Ses sayisi |
|---|---|---|---|
| env1_decay / env1_sustain | 0.89 | 0.61 | 12 |
| filter_drive / env1_attack | 0.79 | 0.07 | 5 |
| osc_a_level / env1_attack | 0.77 | 0.33 | 6 |
| osc_a_level / env1_sustain | 0.76 | 0.26 | 24 |
| osc_a_warp_amt / env2_amount | 0.76 | 0.60 | 5 |
| osc_a_warp_amt / env2_decay | 0.74 | 0.61 | 5 |
| osc_a_level / env1_decay | 0.71 | 0.45 | 13 |
| osc_b_position / osc_b_warp_amt | 0.71 | 0.53 | 3 |
| osc_a_warp_amt / env2_sustain | 0.69 | 0.40 | 4 |
| delay_feedback / delay_mix | 0.64 | 0.60 | 4 |
| osc_b_level / env1_attack | 0.64 | 0.47 | 4 |
| osc_a_level / filter_drive | 0.63 | 0.09 | 19 |
| reverb_decay / reverb_mix | 0.61 | 0.39 | 10 |
| filter_cutoff / filter_keytrack | 0.60 | 0.33 | 8 |
| env2_decay / env2_sustain | 0.60 | 0.31 | 13 |
