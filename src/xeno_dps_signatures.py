# SPDX-License-Identifier: GPL-3.0-or-later
"""Verified guest code shared by the Xenoblade DE 2.0.0 ports."""

from struct import unpack_from

from nxrecomp.nso import nso_info

BUILD_ID = "bb7b2f62784f5faa1282aa5f5c61ef168763dcd7000000000000000000000000"
COOLDOWN_UPDATE = "  c->x[30] = 0x71004d9668ULL; f_71004d9120(c);"
ENEMY_NAME_EDITS = {}
for address in (0x2f4860, 0x2f4c70):
    call = f"  c->x[30] = 0x7100{address:06x}ULL; f_710021e490(c);"
    ENEMY_NAME_EDITS[call] = (
        "  MonadoDpsReadingEnemyName(true);\n" + call + "\n  MonadoDpsReadingEnemyName(false);"
    )
localized_name = "  c->x[30] = 0x7100607d40ULL; f_710057ec30(c);"
ENEMY_NAME_EDITS[localized_name] = localized_name + "\n  MonadoDpsEnemyName(c);"
TRIAL_SHOP_EDITS = {}
for address, opening in ((0x3d0320, "true"), (0x3d0520, "false")):
    entry = f"void f_7100{address:06x}(Ctx *__restrict c) {{"
    TRIAL_SHOP_EDITS[entry] = entry + f"\n  MonadoDpsTrialShop({opening});"
ART_PALETTE_ENTRY = "void f_71002cf520(Ctx *__restrict c) {"
ART_PALETTE_EDIT = ART_PALETTE_ENTRY + """
  MonadoDpsArtRefresh(c, f_710079f600);
  if (const int slot = MonadoDpsArtShortcut(c); slot >= 0) {
    const uint64_t palette = c->x[0];
    const int selected = slot == 9 ? 4 : slot;
    if (slot == 9) {
      Ctx bank = *c;
      bank.x[0] = palette;
      bank.x[1] = 0;
      f_71002d19f0(&bank);
      wr32(palette + 0x1cc, 0);
    }
    wr32(palette + 0x1c8, static_cast<uint32_t>(selected));
    Ctx cursor = *c;
    cursor.x[0] = rd64(rd64(palette + 0x28) + 8);
    cursor.x[1] = rd32(0x7100a0b378ULL + selected * 4);
    f_71002ce920(&cursor);
    if (slot != 9) wr32(palette + 0x50, 1);
  }"""
ART_LAYOUT_ENTRY = "void f_71001fc840(Ctx *__restrict c) {"
ART_LAYOUT_CALL = "  c->x[30] = 0x71001fcc58ULL; f_71001feae0(c);"
ART_BACKDROP_COMPOSE = "L_71007a5c78: if (c->x[19] == 0) goto L_71007a5d6c;"
ART_LAYOUT_EDITS = {
    ART_LAYOUT_ENTRY: ART_LAYOUT_ENTRY + "\n  uint64_t xenoArtClips[9][4]{};",
    ART_LAYOUT_CALL: "  MonadoDpsArtLayout(c, xenoArtClips, f_710079f600);\n" + ART_LAYOUT_CALL,
    ART_BACKDROP_COMPOSE: (
        "L_71007a5c78: MonadoDpsArtBackdrop(c);\n"
        "  if (c->x[19] == 0) goto L_71007a5d6c;"
    ),
}
CONTEXT_INPUT_EDITS = {}
for address, call in (
    (0x2e8620, 'MonadoDpsQte(c, true);'),
    (0x2e8820, 'MonadoDpsQte(c, false);'),
    (0x2e8550, 'MonadoDpsQte(c, false);'),
    (0x2e8e60, 'MonadoDpsQte(c, false);'),
    (0x2d19f0, 'MonadoDpsDirectModifier(c);'),
    (0x2d1a70, 'MonadoDpsDirectModifier(c);'),
    (0x293950, 'MonadoDpsQuestPrompt(c, true);'),
    (0x294020, 'MonadoDpsQuestPrompt(c, false);'),
    (0x2940a0, 'MonadoDpsQuestPrompt(c, false);'),
    (0x33cf00, 'MonadoDpsActionPrompt(c, true);'),
    (0x33c7f0, 'MonadoDpsActionPrompt(c, false);'),
    (0x20f2e0, 'MonadoDpsQteView(c);'),
):
    entry = f'void f_{0x7100000000 + address:x}(Ctx *__restrict c) {{'
    CONTEXT_INPUT_EDITS[entry] = entry + '\n  ' + call
GUEST_SIGNATURES = {
    # Native world-module resolver and Engage/Disengage focus flag.
    0x61cc30: '080040f9a92d00f0080140f9083d43f929f541f9290180b9089948f9007969f8c0035fd6',
    0x59b628: 'c8d247b93405003608010032e0030091c8d207b9c9040294',
    0x59b6d0: '08791f12e0030091c8d207b9a1040294',

    # Native camera modifier input-lock setter, reached only from 161F08.
    0x2d1a70: '085440b93f0000728900805229119f1a08791d120801092a085400b9c0035fd6',

    # Quest result view lifecycle/input flags and center/party-bank transitions.
    0x293950: '7f2303d5ffc301d1fd7b04a9f52b00f9f44f06a9fd030191f40301aaf30300aa',
    0x294020: '7f2303d5fd7bbea9f30b00f9fd030091284a00d0f30300aa082544f908410091',
    0x2940a0: '7f2303d5fd7bbea9f30b00f9fd030091284a00d0f30300aa082544f908410091',
    0x3775c4: '13f440f9f40300aa686e4039680000376866403988080036200080522009003668624039e8080036280040b9',
    0x377918: '88664039c8040037801640f9280080529f1200f988660039',
    0x37762c: '686640391f05007181060054601640f97f6600397f1200f9800000b4080040f9',
    0x2d19f0: '085440b9290000120a011a123f194a6b40030054',
    0x2d1d2c: '9f060071c1010054bf0a007181010054a83900b0f50b40f9e1031f2a004d41fd681640f960e600fdf44f42a9',

    # Timing-circle lifecycle and visible native contextual B prompt.
    0x33cf00: '7f2303d5ff0301d1fd7b01a9f51300f9f44f03a9fd430091086040f9291040f9',
    0x33c7f0: '7f2303d5ffc300d1fd7b01a9f31300f9fd43009108450090f30300aa08d142f9',
    0x33d410: '080c40f9c80200b4095941b93f090072600200542a0040b95f0d0871e00100545f090871000100545f05087181010054690100360971453920008052e9010037',
    0x33d218: '686641b97f5a01b97f6201b9fd7b41a908791f127fb600f97f7201b97f2200f9',
    0x33d04c: '60aa40f9812200917f6201b908010032686601b9fc2dfc97',
    0x248868: '220c40b9231440b9f40301aa21008052f30300aa49000094820a40b9831640b9f503002a16000012e00313aae1031faa42000094820e422948008052',
    0x249250: '681240b908791e12681200b9',
    0x2492b0: '681240b908791e12681200b9',
    0x20f2e0: '000040f9080040f9021140f940001fd6',
    0x2e8620: '7f2303d5e80f1dfcfd7b01a9f44f02a9fd430091080040f90840201ef30301aa',
    0x2e8820: '7f2303d5fd7bbea9f30b00f9fd030091097040f908600391f30300aa3f0108eb',
    0x2e8550: '7f2303d5fd7bbea9f30b00f9fd030091097040f908600391f30300aa3f0108eb',
    0x2e8e60: '7f2303d5fd7bbea9f30b00f9fd030091884700f0f30300aa087942f908410091',
    # Ordinary Art clip constructor, loop parameters and native position setter.
    0x1fcb88: 'b44c00b094820991f5031faa1f2003d51f2003d51f2003d5f70f40f981825ef8e0c30291e2031f2af302158b76220391',
    0x1fcc28: 'e80b40f9e11340f9e70300aa7ff200f9e00316aae20318aae30319aae4031aaae5031b2ae6031caae80300f9a3070094b582049194c2009176f200f9bf8228f1c1f9ff54',
    0x79f600: '0820201e088c40f9e9079f1a2820201eea079f1a0005012d29010a2a0a2540b92a010033094540b90a2500b929011f32094500b9c0035fd6',
    0x79e334: '800940bd602a03bd800d40bd602e03bd88fb1f36801140bd603203bd48fb1736801540bd603603bd801940bd603a03bdc8fa2736801d40bd603e03bd802140bd604203bd',
    # Native animation track records, sampled translation and parent composition.
    0x7a5a70: '086c42f9fb2100f0380440f9990d8052f40301aaf7031faa161940f9c9a20191c8aa0191e82700a9',
    0x7a5c34: '99634079190200b4950a40f99ab300919c6300914803403989035fb88a4740b8e00316aaa202098b687b68f841c35f38a3020a8b00013fd6390700f15a070091a1feff54b30700b4600a40bd',
    0x7a5d6c: 'c042c33cc84244f8c80a00f9c002803dc0c2c43cc082813cc082c53cc042823ca2835ff8e00b40f9990d8052',
    # Native center-command selection and the accepted Engage command.
    0x2d1ce4: '15c441b9f40301aabf02146bc0030054f30300aa14c401b921000094',
    0x2d1da4: '68c641b9090500513f11007142070054',
    0x2cfff0: '490090521f01096b8100005461009052e00313aa93090094',
    # The two native target-name callers and the renderer's localized-text lookup.
    0x2f4848: '9230fa97e1230079e1230091e00700f9e00314aa0da7fc97',
    0x2f4c54: '8f2ffa97e1330079e1430091e00b00f9f7430091e00314aa09a6fc97',
    0x21e4a0: '280040f9e80100b4000040f9f30301aad09d0f94813e0090214c29916da10f94000100b4db9d0f94',
    0x607d30: 'f70300aae00316aae103152abddbfd97282e00f0e10300aa080544f9',
    # Companion recast hook, Arts schema, and native timer consumption.
    0x4d9654: 'f40300aa42fdff97e00314aae10313aaaffeff97880240f9',
    0x4d9440: 'e00314aae10315aae20313aae3079f1ab0eaff97880240f9',
    0x5cbf50: '080440f9080140f9000140f981010034080c80b9099080520801299b297c4093081d098b00a941bd01ad41bd0018211e01102e1e2038201e',
    0x884b0: '280040f909fc4139a9011037018c41bc000940bd03e4002f02805fbc4238201e2038201e4268231e02801fbc01e4002f0068211e000000bdc0035fd6',
    0x84fa0: '614b00d021683e91a23e001243008052e00316aa47a1ff97606a0079',
    0x4d4380: '180302911f0312f1400700547a02188b480742b968ffff344aeb41bd40430691e10315aa43d0ee97',
    # The special follow-up condition reads the playable actor's combo status.
    0x4f4384: '004040f9080040f9081d40f900013fd621188052f30b40f9fd7bc2a8ff2303d58fdfee17',
    0x4d52a0: '7f2303d5fd7bbfa9fd030091082048f9010840b9e00308aa3673ef9700a00691fd7bc1a8ff0f5fd6',
    0xb1f90: '7f2303d5fd7bbea9f30b00f9fd030091a00f00f9a0630091f303012aa9aa159408504591613e40920081179151bbff97f30b40f9fd7bc2a8ff0f5fd6',
    0xa0d00: '08918652290400512801289b00410191c0035fd6',
    0xac1e0: '283c0553085868b80825c11a00010012c0035fd6',
    # Current formation and the playable battle object's parent-world accessors.
    0xb84d0: '7f2303d5ff8300d1fd7b01a9fd430091e00700f9e02300915a911594fd7b41a90850459100811791ff830091',
    0x61ca50: '080040f9a92d0090080140f9083d43f9291946f9290180b9089948f9007969f8c0035fd6',
    0xa0cf4: '3f0d0071e0279f1ac0035fd6',
    0x4eb00c: '080c40f9090040791f0100f1e803891a1f01146b',
    0x4d9b20: '00800191c0035fd6',
    0x29b30: '000440f9770a0014',
    0x2c510: '080440f9001d40f9c0035fd6',
    0x4fe468: 'a83240b908791112e00f803d0801092ae84300b9',
    0x4fc89c: '280104b8e88340b92001833c09028c120801090a',
    0x4fc7a0: 'e83700b9',
    0x4fc8a8: '09028c120801090ae93740b92801082a29018052',
    # The native HUD takes damage bit 8 and uses it for the critical animation.
    0x4fde34: '292c40b9490080364a0700344b3400f06b611191200840fdea1b00b92a210853ea7300392a3d0f53',
    0x22df60: 'c84a00f0086111917fe200b9fd7b41a908410091686a00f9',
    0x22e06c: '2080c03c286041f803c00339f30300aaf40302aa08600ef82800805200808d3c',
    0x22ec30: '09b343393f05007141010054293e0090294d0591aa3d00b04a4939911f010072a80180524101899a',
    0x400090: '7f2303d5e80f1cfcfdfb00a9',
    0x400350: '7f2303d5e80f1cfcfdfb00a9',
    0x0316a0: '7f2303d5ff4303d1fd7b07a9',
    0x0316e4: '214e009021bc3d91',
    0x4e45e4: '1f050071a80180520201959aa8be0094',
    0x4e4614: '880a4079685a0179',
    0x61cb70: '080040f9a92d00f0080140f9',
    0x61c960: '080040f9080140f9083d43f900010391c0035fd6',
    0x58cf30: 'a83200b0e023009108f543f9080140f9',
    0x58cf68: '0848453900050153',
    0x0e4530: '084c483900050153',
    0x58d610: '004952d3',
    0x58d650: '005d57d3',
    0x2496cc: '08a840f9680318b7',
    0x3290c: 'e8003037480118b7',
    0x58e5a8: '010780520110a072644bed97',
    0x51cdc8: '284d289b0241029144ddff97',
    0x61ca90: '295142f9290180b9089948f9007969f8',
    0x5c2158: 'e803152ad716088be8865ff8092100d1',
    0x5c4df0: 'c02100d000501191',
    0x5b9220: '602100b0006c1a91',
    0x5b3cc0: 'c02100d000003d91',
    0x5b8710: '202200b000883591',
    # Active loading sequences and the TrialShop constructor and destructor.
    0x5b2f40: 'c02100b000a42b91c0035fd6',
    0x5be6e0: 'c02100f000782b91c0035fd6',
    0x5c80d0: 'c021009000043291c0035fd6',
    0x5c8110: 'c021009000403291c0035fd6',
    # Transition controller's loading indicator and the fullscreen fade accessor.
    0x61c9c0: '080040f9080140f9083d43f900011f91c0035fd6',
    0xe9e30: 'ff0b00b908410091e80300f901f6019468e247b908011a32',
    0xe9df8: 'e00314aa39f6019468e247b969924e790875181268e207b9',
    0x32746c: 'c13600d021b830913b7f0b94617a40f9',
    0x327fb4: '618240f9a063009169bd1194413600f0217c0691a06300914dbe1194',
    0x58dfbc: '0834009008a12c91000140f9ae71f1970820201ee0179f1a',
    0x61cca0: '297142f9290180b9089948f9007969f8c0035fd6',
    0x1ea698: '7ec91094082040f9fd7b41a9007140bd',
    # Time Trial trade menu object lifetime.
    0x3d0320: '7f2303d5fd7bbca9f70b00f9f65702a9',
    0x3d04e8: '880a40f982310090426829916002158b010540f99989f197',
    0x3d0520: '7f2303d5ffc300d1fd7b01a9f44f02a9',
    # Ordinary palette update, confirm flag, cursor update, and Chain Attack gate.
    0x2cf520: '085440b9082700367f2303d5ff0304d1fd7b0da9f6570ea9f44f0fa9fd430391f30300aa480010367f5200b9',
    0x2cf7a4: '000940bd01102e1e0020211ea5100054',
    0x2ce920: '00f447f93f00007121a09f5a08884fb902110453e7bbfc17',
    0x2d23f8: '09c841b93f210071e900005414b00691e80314aa890640b93f0d0071010900544f000014c83900b008e10d910a5041390879a9b8ea013037',
    0x5cea2c: 'f9ebea97680e40f9e0230091e80700f9c937019408a840f9080173b208a800f9e02300916c3801941f5014b9e00313aa',
    0x5cf0d8: '00102e1e62008052e1031faa7747ec97e00300911d36019408a840f908f9729208a800f9e0030091c03601941f5014b9e0030091',
    # GetNpadState and the game's next instruction for each supported pad style.
    0x97aa28: 'e0030091a11300d1485f0194e2030091e00313aa',
    0x97aa94: 'a11300d1b8c20eb9315f0194e2030091e00313aa',
    0x97aac0: 'e0030091a11300d12a5f0194e2030091e00313aa',
    0x97aafc: 'e0030091a11300d11f5f0194e2030091e00313aa',
    0x97ab7c: 'e0030091a11300d1035f0194e2030091e00313aa',
}


def verify_main(path, overrides=None):
    info = nso_info(path.read_bytes())
    if info["build_id"] != BUILD_ID or not all(segment["sha_ok"] for segment in info["segments"]):
        raise ValueError(f"Unsupported or invalid XCDE 2.0.0 main NSO: {path}")
    text = info["segments"][0]
    if text["vaddr"] != 0:
        raise ValueError(f"Unexpected guest text address in {path}")
    signatures = GUEST_SIGNATURES | (overrides(text["data"]) if overrides else {})
    for address, signature in signatures.items():
        expected = bytes.fromhex(signature)
        if text["data"][address:address + len(expected)] != expected:
            raise ValueError(f"Xeno DPS hook conflict at main+0x{address:x} in {path}")
    rodata, data = info["segments"][1:]
    order_offset = 0xa0b378 - rodata["vaddr"]
    if unpack_from("<9I", rodata["data"], order_offset) != (7, 5, 3, 1, 0, 2, 4, 6, 8):
        raise ValueError(f"Unexpected native Art order in {path}")
    clips_offset = 0xb91248 - data["vaddr"]
    for slot in range(9):
        clips = unpack_from("<6Q", data["data"], clips_offset + slot * 48)
        for prefix, pointer in zip(("Arts", "Chance", "Recast", "Cursor"), clips):
            name = f"{prefix}_{slot + 1:02}_mc".encode() + b"\0"
            offset = pointer - rodata["vaddr"]
            if offset < 0 or rodata["data"][offset:offset + len(name)] != name:
                raise ValueError(f"Unexpected native Art clip {prefix} for slot {slot + 1} in {path}")
