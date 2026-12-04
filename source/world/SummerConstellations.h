#pragma once

#include <DirectXMath.h>

namespace SummerConstellations
{
    // Equatorial coordinates in J2000 degrees from the Yale Bright Star Catalog.
    // HR numbers identify the selected component of double stars.
    using DirectX::XMFLOAT2;

    struct Link
    {
        XMFLOAT2 from;
        XMFLOAT2 to;
    };

    namespace Lyra
    {
        inline constexpr XMFLOAT2 Vega{ 279.234583f, 38.783611f }; // HR 7001
        inline constexpr XMFLOAT2 Epsilon{ 281.085000f, 39.670000f }; // HR 7051
        inline constexpr XMFLOAT2 Zeta{ 281.193333f, 37.605000f }; // HR 7056
        inline constexpr XMFLOAT2 Delta{ 283.625833f, 36.898889f }; // HR 7139
        inline constexpr XMFLOAT2 Beta{ 282.520000f, 33.362778f }; // HR 7106
        inline constexpr XMFLOAT2 Gamma{ 284.735833f, 32.689444f }; // HR 7178
    }

    namespace Aquila
    {
        inline constexpr XMFLOAT2 Altair{ 297.695833f, 8.868333f }; // HR 7557
        inline constexpr XMFLOAT2 Tarazed{ 296.565000f, 10.613333f }; // HR 7525
        inline constexpr XMFLOAT2 Alshain{ 298.828333f, 6.406667f }; // HR 7602
        inline constexpr XMFLOAT2 Delta{ 291.374583f, 3.114722f }; // HR 7377
        inline constexpr XMFLOAT2 Epsilon{ 284.905833f, 15.068333f }; // HR 7176
        inline constexpr XMFLOAT2 Zeta{ 286.352500f, 13.863333f }; // HR 7235
        inline constexpr XMFLOAT2 Eta{ 298.118333f, 1.005556f }; // HR 7570
        inline constexpr XMFLOAT2 Theta{ 302.826250f, -0.821389f }; // HR 7710
        inline constexpr XMFLOAT2 Lambda{ 286.562083f, -4.882500f }; // HR 7236
    }

    namespace Cygnus
    {
        inline constexpr XMFLOAT2 Deneb{ 310.357917f, 45.280278f }; // HR 7924
        inline constexpr XMFLOAT2 Sadr{ 305.557083f, 40.256667f }; // HR 7796
        inline constexpr XMFLOAT2 Eta{ 299.076667f, 35.083333f }; // HR 7615
        inline constexpr XMFLOAT2 Albireo{ 292.680417f, 27.959722f }; // HR 7417
        inline constexpr XMFLOAT2 Delta{ 296.243750f, 45.130833f }; // HR 7528
        inline constexpr XMFLOAT2 Epsilon{ 311.552917f, 33.970278f }; // HR 7949
    }

    namespace Scorpius
    {
        inline constexpr XMFLOAT2 Antares{ 247.351667f, -26.431944f }; // HR 6134
        inline constexpr XMFLOAT2 Beta{ 241.359167f, -19.805556f }; // HR 5984
        inline constexpr XMFLOAT2 Delta{ 240.083333f, -22.621667f }; // HR 5953
        inline constexpr XMFLOAT2 Pi{ 239.712917f, -26.114167f }; // HR 5944
        inline constexpr XMFLOAT2 Sigma{ 245.297083f, -25.592778f }; // HR 6084
        inline constexpr XMFLOAT2 Tau{ 248.970833f, -28.216111f }; // HR 6165
        inline constexpr XMFLOAT2 Epsilon{ 252.540833f, -34.293333f }; // HR 6241
        inline constexpr XMFLOAT2 Mu{ 252.967500f, -38.047500f }; // HR 6247
        inline constexpr XMFLOAT2 Zeta{ 253.645833f, -42.361389f }; // HR 6271
        inline constexpr XMFLOAT2 Eta{ 258.038333f, -43.239167f }; // HR 6380
        inline constexpr XMFLOAT2 Theta{ 264.330000f, -42.997778f }; // HR 6553
        inline constexpr XMFLOAT2 Iota{ 266.896250f, -40.126944f }; // HR 6615
        inline constexpr XMFLOAT2 Kappa{ 265.622083f, -39.030000f }; // HR 6580
        inline constexpr XMFLOAT2 Lambda{ 263.402083f, -37.103889f }; // HR 6527
        inline constexpr XMFLOAT2 Upsilon{ 262.690833f, -37.295833f }; // HR 6508
    }

    namespace Sagittarius
    {
        inline constexpr XMFLOAT2 Mu{ 273.440833f, -21.058889f }; // HR 6812
        inline constexpr XMFLOAT2 Lambda{ 276.992500f, -25.421667f }; // HR 6913
        inline constexpr XMFLOAT2 Phi{ 281.414167f, -26.990833f }; // HR 7039
        inline constexpr XMFLOAT2 Sigma{ 283.816250f, -26.296667f }; // HR 7121
        inline constexpr XMFLOAT2 Tau{ 286.735000f, -27.670556f }; // HR 7234
        inline constexpr XMFLOAT2 Zeta{ 285.652917f, -29.880278f }; // HR 7194
    }

    namespace UrsaMajor
    {
        inline constexpr XMFLOAT2 Alpha{ 165.932083f, 61.750833f }; // HR 4301
        inline constexpr XMFLOAT2 Beta{ 165.460417f, 56.382500f }; // HR 4295
        inline constexpr XMFLOAT2 Gamma{ 178.457500f, 53.694722f }; // HR 4554
        inline constexpr XMFLOAT2 Delta{ 183.856667f, 57.032500f }; // HR 4660
        inline constexpr XMFLOAT2 Epsilon{ 193.507083f, 55.959722f }; // HR 4905
        inline constexpr XMFLOAT2 Zeta{ 200.981250f, 54.925278f }; // HR 5054
        inline constexpr XMFLOAT2 Eta{ 206.885000f, 49.313333f }; // HR 5191
    }

    namespace UrsaMinor
    {
        inline constexpr XMFLOAT2 Alpha{ 37.952917f, 89.264167f }; // HR 424
        inline constexpr XMFLOAT2 Delta{ 263.053750f, 86.586389f }; // HR 6789
        inline constexpr XMFLOAT2 Epsilon{ 251.492083f, 82.037222f }; // HR 6322
        inline constexpr XMFLOAT2 Zeta{ 236.014583f, 77.794444f }; // HR 5903
        inline constexpr XMFLOAT2 Beta{ 222.676250f, 74.155556f }; // HR 5563
        inline constexpr XMFLOAT2 Gamma{ 230.182083f, 71.833889f }; // HR 5735
        inline constexpr XMFLOAT2 Eta{ 244.376250f, 75.755278f }; // HR 6116
    }

    namespace Cassiopeia
    {
        inline constexpr XMFLOAT2 Beta{ 2.294583f, 59.149722f }; // HR 21
        inline constexpr XMFLOAT2 Alpha{ 10.127083f, 56.537222f }; // HR 168
        inline constexpr XMFLOAT2 Gamma{ 14.177083f, 60.716667f }; // HR 264
        inline constexpr XMFLOAT2 Delta{ 21.454167f, 60.235278f }; // HR 403
        inline constexpr XMFLOAT2 Epsilon{ 28.598750f, 63.670000f }; // HR 542
    }

    namespace Cepheus
    {
        inline constexpr XMFLOAT2 Alpha{ 319.645000f, 62.585556f }; // HR 8162
        inline constexpr XMFLOAT2 Beta{ 322.165000f, 70.560833f }; // HR 8238
        inline constexpr XMFLOAT2 Gamma{ 354.836667f, 77.632500f }; // HR 8974
        inline constexpr XMFLOAT2 Iota{ 342.420000f, 66.200556f }; // HR 8694
        inline constexpr XMFLOAT2 Zeta{ 332.713750f, 58.201111f }; // HR 8465
    }

    namespace Draco
    {
        inline constexpr XMFLOAT2 Lambda{ 172.850833f, 69.331111f }; // HR 4434
        inline constexpr XMFLOAT2 Kappa{ 188.370833f, 69.788333f }; // HR 4787
        inline constexpr XMFLOAT2 Alpha{ 211.097083f, 64.375833f }; // HR 5291
        inline constexpr XMFLOAT2 Iota{ 231.232500f, 58.966111f }; // HR 5744
        inline constexpr XMFLOAT2 Theta{ 240.472083f, 58.565278f }; // HR 5986
        inline constexpr XMFLOAT2 Eta{ 245.997917f, 61.514167f }; // HR 6132
        inline constexpr XMFLOAT2 Zeta{ 257.196667f, 65.714722f }; // HR 6396
        inline constexpr XMFLOAT2 Chi{ 275.264167f, 72.732778f }; // HR 6927
        inline constexpr XMFLOAT2 Delta{ 288.138750f, 67.661667f }; // HR 7310
        inline constexpr XMFLOAT2 Xi{ 268.382083f, 56.872778f }; // HR 6688
        inline constexpr XMFLOAT2 Nu{ 263.066667f, 55.173056f }; // HR 6555
        inline constexpr XMFLOAT2 Beta{ 262.608333f, 52.301389f }; // HR 6536
        inline constexpr XMFLOAT2 Gamma{ 269.151667f, 51.488889f }; // HR 6705
    }

    namespace Hercules
    {
        inline constexpr XMFLOAT2 Pi{ 258.761667f, 36.809167f }; // HR 6418
        inline constexpr XMFLOAT2 Eta{ 250.724167f, 38.922222f }; // HR 6220
        inline constexpr XMFLOAT2 Zeta{ 250.321667f, 31.603056f }; // HR 6212
        inline constexpr XMFLOAT2 Epsilon{ 255.072500f, 30.926389f }; // HR 6324
        inline constexpr XMFLOAT2 Sigma{ 248.525833f, 42.436944f }; // HR 6168
        inline constexpr XMFLOAT2 Tau{ 244.935000f, 46.313333f }; // HR 6092
        inline constexpr XMFLOAT2 Rho{ 260.920833f, 37.145833f }; // HR 6485
        inline constexpr XMFLOAT2 Theta{ 269.063333f, 37.250556f }; // HR 6695
        inline constexpr XMFLOAT2 Beta{ 247.555000f, 21.489722f }; // HR 6148
        inline constexpr XMFLOAT2 Alpha{ 258.662083f, 14.390278f }; // HR 6406
        inline constexpr XMFLOAT2 Delta{ 258.757917f, 24.839167f }; // HR 6410
        inline constexpr XMFLOAT2 Lambda{ 262.684583f, 26.110556f }; // HR 6526
    }

    namespace CoronaBorealis
    {
        inline constexpr XMFLOAT2 Theta{ 233.232500f, 31.359167f }; // HR 5778
        inline constexpr XMFLOAT2 Beta{ 231.957083f, 29.105833f }; // HR 5747
        inline constexpr XMFLOAT2 Alpha{ 233.672083f, 26.714722f }; // HR 5793
        inline constexpr XMFLOAT2 Gamma{ 235.685833f, 26.295556f }; // HR 5849
        inline constexpr XMFLOAT2 Delta{ 237.398750f, 26.068333f }; // HR 5889
        inline constexpr XMFLOAT2 Epsilon{ 239.397083f, 26.877778f }; // HR 5947
        inline constexpr XMFLOAT2 Iota{ 240.360833f, 29.851111f }; // HR 5971
    }

    namespace Bootes
    {
        inline constexpr XMFLOAT2 Alpha{ 213.915417f, 19.182500f }; // HR 5340
        inline constexpr XMFLOAT2 Epsilon{ 221.246667f, 27.074167f }; // HR 5506
        inline constexpr XMFLOAT2 Delta{ 228.875833f, 33.314722f }; // HR 5681
        inline constexpr XMFLOAT2 Beta{ 225.486667f, 40.390556f }; // HR 5602
        inline constexpr XMFLOAT2 Gamma{ 218.019583f, 38.308333f }; // HR 5435
        inline constexpr XMFLOAT2 Rho{ 217.957500f, 30.371389f }; // HR 5429
        inline constexpr XMFLOAT2 Eta{ 208.671250f, 18.397778f }; // HR 5235
    }

    namespace Delphinus
    {
        inline constexpr XMFLOAT2 Alpha{ 309.909583f, 15.911944f }; // HR 7906
        inline constexpr XMFLOAT2 Beta{ 309.387500f, 14.595278f }; // HR 7882
        inline constexpr XMFLOAT2 Delta{ 310.864583f, 15.074444f }; // HR 7928
        inline constexpr XMFLOAT2 Gamma{ 311.664583f, 16.124167f }; // HR 7948
        inline constexpr XMFLOAT2 Epsilon{ 308.303333f, 11.303333f }; // HR 7852
    }

    namespace Sagitta
    {
        inline constexpr XMFLOAT2 Alpha{ 295.024167f, 18.013889f }; // HR 7479
        inline constexpr XMFLOAT2 Delta{ 296.847083f, 18.534167f }; // HR 7536
        inline constexpr XMFLOAT2 Gamma{ 299.689167f, 19.492222f }; // HR 7635
        inline constexpr XMFLOAT2 Beta{ 295.262083f, 17.476111f }; // HR 7488
    }

    namespace Scutum
    {
        inline constexpr XMFLOAT2 Alpha{ 278.801667f, -8.244167f }; // HR 6973
        inline constexpr XMFLOAT2 Beta{ 281.793750f, -4.747778f }; // HR 7063
        inline constexpr XMFLOAT2 Delta{ 280.568333f, -9.052500f }; // HR 7020
        inline constexpr XMFLOAT2 Epsilon{ 280.880417f, -8.275278f }; // HR 7032
    }

    namespace Ophiuchus
    {
        inline constexpr XMFLOAT2 Alpha{ 263.733750f, 12.560000f }; // HR 6556
        inline constexpr XMFLOAT2 Beta{ 265.868333f, 4.567222f }; // HR 6603
        inline constexpr XMFLOAT2 Nu{ 269.756667f, -9.773611f }; // HR 6698
        inline constexpr XMFLOAT2 Eta{ 257.594583f, -15.724722f }; // HR 6378
        inline constexpr XMFLOAT2 Zeta{ 249.289583f, -10.567222f }; // HR 6175
        inline constexpr XMFLOAT2 Epsilon{ 244.580417f, -4.692500f }; // HR 6075
        inline constexpr XMFLOAT2 Delta{ 243.586250f, -3.694444f }; // HR 6056
        inline constexpr XMFLOAT2 Kappa{ 254.417083f, 9.375000f }; // HR 6299
    }

    namespace Serpens
    {
        inline constexpr XMFLOAT2 Kappa{ 237.185000f, 18.141667f }; // HR 5879
        inline constexpr XMFLOAT2 Beta{ 236.547083f, 15.421944f }; // HR 5867
        inline constexpr XMFLOAT2 Gamma{ 239.113333f, 15.661667f }; // HR 5933
        inline constexpr XMFLOAT2 Delta{ 233.700417f, 10.537500f }; // HR 5788
        inline constexpr XMFLOAT2 Alpha{ 236.067083f, 6.425556f }; // HR 5854
        inline constexpr XMFLOAT2 Epsilon{ 237.704167f, 4.477778f }; // HR 5892
        inline constexpr XMFLOAT2 Mu{ 237.405000f, -3.430278f }; // HR 5881
        inline constexpr XMFLOAT2 Xi{ 264.396667f, -15.398611f }; // HR 6561
        inline constexpr XMFLOAT2 Nu{ 260.207083f, -12.846944f }; // HR 6446
        inline constexpr XMFLOAT2 Eta{ 275.327500f, -2.898889f }; // HR 6869
        inline constexpr XMFLOAT2 Theta{ 284.055000f, 4.203611f }; // HR 7141
    }

    namespace Pegasus
    {
        inline constexpr XMFLOAT2 Alpha{ 346.190417f, 15.205278f }; // HR 8781
        inline constexpr XMFLOAT2 Beta{ 345.943750f, 28.082778f }; // HR 8775
        inline constexpr XMFLOAT2 Gamma{ 3.309167f, 15.183611f }; // HR 39
        inline constexpr XMFLOAT2 Theta{ 332.550000f, 6.197778f }; // HR 8450
        inline constexpr XMFLOAT2 Epsilon{ 326.046667f, 9.875000f }; // HR 8308
        inline constexpr XMFLOAT2 Eta{ 340.750417f, 30.221389f }; // HR 8650
        inline constexpr XMFLOAT2 Pi{ 332.496667f, 33.178333f }; // HR 8454
    }

    namespace Andromeda
    {
        inline constexpr XMFLOAT2 Alpha{ 2.097083f, 29.090556f }; // HR 15
        inline constexpr XMFLOAT2 Delta{ 9.832083f, 30.860833f }; // HR 165
        inline constexpr XMFLOAT2 Beta{ 17.432917f, 35.620556f }; // HR 337
        inline constexpr XMFLOAT2 Gamma{ 30.975000f, 42.329722f }; // HR 603
        inline constexpr XMFLOAT2 Mu{ 14.188333f, 38.499444f }; // HR 269
        inline constexpr XMFLOAT2 Nu{ 12.453333f, 41.078889f }; // HR 226
    }

    namespace Perseus
    {
        inline constexpr XMFLOAT2 Eta{ 42.674167f, 55.895556f }; // HR 834
        inline constexpr XMFLOAT2 Gamma{ 46.199167f, 53.506389f }; // HR 915
        inline constexpr XMFLOAT2 Alpha{ 51.080833f, 49.861111f }; // HR 1017
        inline constexpr XMFLOAT2 Delta{ 55.731250f, 47.787500f }; // HR 1122
        inline constexpr XMFLOAT2 Epsilon{ 59.463333f, 40.010278f }; // HR 1220
        inline constexpr XMFLOAT2 Zeta{ 58.532917f, 31.883611f }; // HR 1203
        inline constexpr XMFLOAT2 Kappa{ 47.374167f, 44.857222f }; // HR 941
        inline constexpr XMFLOAT2 Beta{ 47.042083f, 40.955556f }; // HR 936
        inline constexpr XMFLOAT2 Rho{ 46.294167f, 38.840278f }; // HR 921
    }

    namespace Libra
    {
        inline constexpr XMFLOAT2 Alpha{ 222.719583f, -16.041667f }; // HR 5531
        inline constexpr XMFLOAT2 Beta{ 229.251667f, -9.383056f }; // HR 5685
        inline constexpr XMFLOAT2 Gamma{ 233.881667f, -14.789444f }; // HR 5787
        inline constexpr XMFLOAT2 Sigma{ 226.017500f, -25.281944f }; // HR 5603
    }

    namespace Equuleus
    {
        inline constexpr XMFLOAT2 Alpha{ 318.955833f, 5.247778f }; // HR 8131
        inline constexpr XMFLOAT2 Beta{ 320.723333f, 6.811111f }; // HR 8178
        inline constexpr XMFLOAT2 Delta{ 318.620417f, 10.006944f }; // HR 8123
        inline constexpr XMFLOAT2 Gamma{ 317.585417f, 10.131667f }; // HR 8097
    }

    namespace Triangulum
    {
        inline constexpr XMFLOAT2 Alpha{ 28.270417f, 29.578889f }; // HR 544
        inline constexpr XMFLOAT2 Beta{ 32.385833f, 34.987222f }; // HR 622
        inline constexpr XMFLOAT2 Gamma{ 34.328750f, 33.847222f }; // HR 664
    }

    namespace Aries
    {
        inline constexpr XMFLOAT2 Alpha{ 31.793333f, 23.462500f }; // HR 617
        inline constexpr XMFLOAT2 Beta{ 28.660000f, 20.808056f }; // HR 553
        inline constexpr XMFLOAT2 Gamma{ 28.382500f, 19.293611f }; // HR 546
    }

    inline constexpr Link links[] = {
        // Lyra
        { Lyra::Vega, Lyra::Epsilon },
        { Lyra::Epsilon, Lyra::Zeta },
        { Lyra::Zeta, Lyra::Vega },
        { Lyra::Zeta, Lyra::Delta },
        { Lyra::Delta, Lyra::Gamma },
        { Lyra::Gamma, Lyra::Beta },
        { Lyra::Beta, Lyra::Zeta },
        // Aquila
        { Aquila::Tarazed, Aquila::Altair },
        { Aquila::Altair, Aquila::Alshain },
        { Aquila::Altair, Aquila::Delta },
        { Aquila::Delta, Aquila::Zeta },
        { Aquila::Zeta, Aquila::Epsilon },
        { Aquila::Alshain, Aquila::Eta },
        { Aquila::Eta, Aquila::Theta },
        { Aquila::Delta, Aquila::Eta },
        { Aquila::Delta, Aquila::Lambda },
        // Cygnus
        { Cygnus::Deneb, Cygnus::Sadr },
        { Cygnus::Sadr, Cygnus::Eta },
        { Cygnus::Eta, Cygnus::Albireo },
        { Cygnus::Delta, Cygnus::Sadr },
        { Cygnus::Sadr, Cygnus::Epsilon },
        // Scorpius
        { Scorpius::Beta, Scorpius::Delta },
        { Scorpius::Pi, Scorpius::Delta },
        { Scorpius::Delta, Scorpius::Sigma },
        { Scorpius::Sigma, Scorpius::Antares },
        { Scorpius::Antares, Scorpius::Tau },
        { Scorpius::Tau, Scorpius::Epsilon },
        { Scorpius::Epsilon, Scorpius::Mu },
        { Scorpius::Mu, Scorpius::Zeta },
        { Scorpius::Zeta, Scorpius::Eta },
        { Scorpius::Eta, Scorpius::Theta },
        { Scorpius::Theta, Scorpius::Iota },
        { Scorpius::Iota, Scorpius::Kappa },
        { Scorpius::Kappa, Scorpius::Lambda },
        { Scorpius::Lambda, Scorpius::Upsilon },
        // Southern Dipper
        { Sagittarius::Mu, Sagittarius::Lambda },
        { Sagittarius::Lambda, Sagittarius::Phi },
        { Sagittarius::Phi, Sagittarius::Sigma },
        { Sagittarius::Sigma, Sagittarius::Tau },
        { Sagittarius::Tau, Sagittarius::Zeta },
        { Sagittarius::Zeta, Sagittarius::Phi },
        // Big Dipper
        { UrsaMajor::Alpha, UrsaMajor::Beta },
        { UrsaMajor::Beta, UrsaMajor::Gamma },
        { UrsaMajor::Gamma, UrsaMajor::Delta },
        { UrsaMajor::Delta, UrsaMajor::Alpha },
        { UrsaMajor::Delta, UrsaMajor::Epsilon },
        { UrsaMajor::Epsilon, UrsaMajor::Zeta },
        { UrsaMajor::Zeta, UrsaMajor::Eta },
        // Little Dipper
        { UrsaMinor::Alpha, UrsaMinor::Delta },
        { UrsaMinor::Delta, UrsaMinor::Epsilon },
        { UrsaMinor::Epsilon, UrsaMinor::Zeta },
        { UrsaMinor::Zeta, UrsaMinor::Beta },
        { UrsaMinor::Beta, UrsaMinor::Gamma },
        { UrsaMinor::Gamma, UrsaMinor::Eta },
        { UrsaMinor::Eta, UrsaMinor::Zeta },
        // Cassiopeia
        { Cassiopeia::Beta, Cassiopeia::Alpha },
        { Cassiopeia::Alpha, Cassiopeia::Gamma },
        { Cassiopeia::Gamma, Cassiopeia::Delta },
        { Cassiopeia::Delta, Cassiopeia::Epsilon },
        // Cepheus
        { Cepheus::Alpha, Cepheus::Beta },
        { Cepheus::Beta, Cepheus::Gamma },
        { Cepheus::Gamma, Cepheus::Iota },
        { Cepheus::Iota, Cepheus::Zeta },
        { Cepheus::Zeta, Cepheus::Alpha },
        // Draco
        { Draco::Lambda, Draco::Kappa },
        { Draco::Kappa, Draco::Alpha },
        { Draco::Alpha, Draco::Iota },
        { Draco::Iota, Draco::Theta },
        { Draco::Theta, Draco::Eta },
        { Draco::Eta, Draco::Zeta },
        { Draco::Zeta, Draco::Chi },
        { Draco::Chi, Draco::Delta },
        { Draco::Delta, Draco::Xi },
        { Draco::Xi, Draco::Nu },
        { Draco::Nu, Draco::Beta },
        { Draco::Beta, Draco::Gamma },
        { Draco::Gamma, Draco::Xi },
        // Hercules
        { Hercules::Pi, Hercules::Eta },
        { Hercules::Eta, Hercules::Zeta },
        { Hercules::Zeta, Hercules::Epsilon },
        { Hercules::Epsilon, Hercules::Pi },
        { Hercules::Eta, Hercules::Sigma },
        { Hercules::Sigma, Hercules::Tau },
        { Hercules::Pi, Hercules::Rho },
        { Hercules::Rho, Hercules::Theta },
        { Hercules::Zeta, Hercules::Beta },
        { Hercules::Beta, Hercules::Alpha },
        { Hercules::Epsilon, Hercules::Delta },
        { Hercules::Delta, Hercules::Lambda },
        // CoronaBorealis
        { CoronaBorealis::Theta, CoronaBorealis::Beta },
        { CoronaBorealis::Beta, CoronaBorealis::Alpha },
        { CoronaBorealis::Alpha, CoronaBorealis::Gamma },
        { CoronaBorealis::Gamma, CoronaBorealis::Delta },
        { CoronaBorealis::Delta, CoronaBorealis::Epsilon },
        { CoronaBorealis::Epsilon, CoronaBorealis::Iota },
        // Bootes
        { Bootes::Alpha, Bootes::Epsilon },
        { Bootes::Epsilon, Bootes::Delta },
        { Bootes::Delta, Bootes::Beta },
        { Bootes::Beta, Bootes::Gamma },
        { Bootes::Gamma, Bootes::Rho },
        { Bootes::Rho, Bootes::Alpha },
        { Bootes::Alpha, Bootes::Eta },
        // Delphinus
        { Delphinus::Alpha, Delphinus::Beta },
        { Delphinus::Beta, Delphinus::Delta },
        { Delphinus::Delta, Delphinus::Gamma },
        { Delphinus::Gamma, Delphinus::Alpha },
        { Delphinus::Beta, Delphinus::Epsilon },
        // Sagitta
        { Sagitta::Alpha, Sagitta::Delta },
        { Sagitta::Delta, Sagitta::Gamma },
        { Sagitta::Beta, Sagitta::Delta },
        // Scutum
        { Scutum::Alpha, Scutum::Beta },
        { Scutum::Beta, Scutum::Delta },
        { Scutum::Delta, Scutum::Epsilon },
        { Scutum::Epsilon, Scutum::Alpha },
        // Ophiuchus
        { Ophiuchus::Alpha, Ophiuchus::Beta },
        { Ophiuchus::Beta, Ophiuchus::Nu },
        { Ophiuchus::Nu, Ophiuchus::Eta },
        { Ophiuchus::Eta, Ophiuchus::Zeta },
        { Ophiuchus::Zeta, Ophiuchus::Epsilon },
        { Ophiuchus::Epsilon, Ophiuchus::Delta },
        { Ophiuchus::Delta, Ophiuchus::Kappa },
        { Ophiuchus::Kappa, Ophiuchus::Alpha },
        // Serpens
        { Serpens::Kappa, Serpens::Beta },
        { Serpens::Beta, Serpens::Gamma },
        { Serpens::Gamma, Serpens::Kappa },
        { Serpens::Beta, Serpens::Delta },
        { Serpens::Delta, Serpens::Alpha },
        { Serpens::Alpha, Serpens::Epsilon },
        { Serpens::Epsilon, Serpens::Mu },
        { Serpens::Xi, Serpens::Nu },
        { Serpens::Nu, Serpens::Eta },
        { Serpens::Eta, Serpens::Theta },
        // Pegasus
        { Pegasus::Alpha, Pegasus::Beta },
        { Pegasus::Beta, Andromeda::Alpha },
        { Andromeda::Alpha, Pegasus::Gamma },
        { Pegasus::Gamma, Pegasus::Alpha },
        { Pegasus::Alpha, Pegasus::Theta },
        { Pegasus::Theta, Pegasus::Epsilon },
        { Pegasus::Beta, Pegasus::Eta },
        { Pegasus::Eta, Pegasus::Pi },
        // Andromeda
        { Andromeda::Alpha, Andromeda::Delta },
        { Andromeda::Delta, Andromeda::Beta },
        { Andromeda::Beta, Andromeda::Gamma },
        { Andromeda::Beta, Andromeda::Mu },
        { Andromeda::Mu, Andromeda::Nu },
        // Perseus
        { Perseus::Eta, Perseus::Gamma },
        { Perseus::Gamma, Perseus::Alpha },
        { Perseus::Alpha, Perseus::Delta },
        { Perseus::Delta, Perseus::Epsilon },
        { Perseus::Epsilon, Perseus::Zeta },
        { Perseus::Alpha, Perseus::Kappa },
        { Perseus::Kappa, Perseus::Beta },
        { Perseus::Beta, Perseus::Rho },
        // Libra
        { Libra::Alpha, Libra::Beta },
        { Libra::Beta, Libra::Gamma },
        { Libra::Gamma, Libra::Sigma },
        { Libra::Sigma, Libra::Alpha },
        // Equuleus
        { Equuleus::Alpha, Equuleus::Beta },
        { Equuleus::Beta, Equuleus::Delta },
        { Equuleus::Delta, Equuleus::Gamma },
        { Equuleus::Gamma, Equuleus::Alpha },
        // Triangulum
        { Triangulum::Alpha, Triangulum::Beta },
        { Triangulum::Beta, Triangulum::Gamma },
        { Triangulum::Gamma, Triangulum::Alpha },
        // Aries
        { Aries::Alpha, Aries::Beta },
        { Aries::Beta, Aries::Gamma },
    };
}
