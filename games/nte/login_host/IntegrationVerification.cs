using System.Buffers.Binary;
using System.Diagnostics;
using System.Text;
using Nte.Login;

namespace Nte.LoginHost;

internal static class IntegrationVerification
{
    internal static int Run()
    {
        int checks = 0;
        void Check(bool value) { if (!value) throw new InvalidOperationException("Integration fixture failed."); checks++; }
        void Reject(Action action)
        {
            try { action(); } catch (InvalidDataException) { checks++; return; }
            catch (NteGlobalLaunchException) { checks++; return; }
            catch (NteCnLaunchException) { checks++; return; }
            catch (FileNotFoundException) { checks++; return; }
            catch (ArgumentException) { checks++; return; }
            throw new InvalidOperationException("Invalid contract accepted.");
        }
        foreach (var protocol in new[] { NteSdkProtocol.Cn208, NteSdkProtocol.Cn209, NteSdkProtocol.Overseas208, NteSdkProtocol.Overseas209 })
        {
            const int pid = 1234;
            byte[] frame = new byte[1244];
            BinaryPrimitives.WriteUInt32LittleEndian(frame, 0x6B647331);
            BinaryPrimitives.WriteInt32LittleEndian(frame.AsSpan(8), frame.Length);
            Encoding.Unicode.GetBytes(protocol.Application).CopyTo(frame, 12 + 4);
            Encoding.Unicode.GetBytes(protocol.Version).CopyTo(frame, 12 + 0x40C);
            for (int i = 12; i < frame.Length; i++) frame[i] ^= unchecked((byte)pid);
            using var registration = protocol.ReadRegistration(frame, pid);
            Check(registration.Protocol == protocol && registration.ClientId == pid);
            Reject(() => protocol.ReadRegistration(frame, pid + 1).Dispose());
            Reject(() => protocol.ReadRegistration(frame.AsSpan(0, 1243), pid).Dispose());
            frame[4] = 1; Reject(() => protocol.ReadRegistration(frame, pid).Dispose());
        }
        var global = NteOverseasRegion.Global209;
        Check(NteOverseasRegion.Resolve(NteHostRegion.Global, global.ImageSha256.ToLowerInvariant(), global.BridgeSha256) == global);
        Check(global.Protocol == NteSdkProtocol.Overseas209 && global.Sdk.ConfigurationKeyRva == 0xFAD728);
        Check(global.Sdk.ConfigurationKeyStorage == NteOverseasKeyStorage.Base64Ascii24);
        Reject(() => NteOverseasRegion.Resolve(NteHostRegion.Global, global.ImageSha256, NteOverseasRegion.Global.BridgeSha256));
        Reject(() => NteOverseasRegion.Resolve(NteHostRegion.Taiwan, global.ImageSha256, global.BridgeSha256));
        var updated = NteOverseasRegion.Global209Updated;
        Check(NteOverseasRegion.Resolve(NteHostRegion.Global, updated.ImageSha256.ToLowerInvariant(), updated.BridgeSha256) == updated);
        Check(updated.Protocol == NteSdkProtocol.Overseas209 && updated.Sdk.ConfigurationKeyRva == 0x1014A78);
        Check(updated.Sdk.ConfigurationKeyStorage == NteOverseasKeyStorage.Xor5ARaw16);
        Check(updated.Sdk.DeviceStatisticsVersion == "4.226.0" && updated.BridgeSha256 == global.BridgeSha256);
        Reject(() => NteOverseasRegion.Resolve(NteHostRegion.Global, updated.ImageSha256, NteOverseasRegion.Global.BridgeSha256));
        Reject(() => NteOverseasRegion.Resolve(NteHostRegion.Global, NteOverseasRegion.Global.ImageSha256, updated.BridgeSha256));
        Reject(() => NteOverseasRegion.Resolve(NteHostRegion.Taiwan, updated.ImageSha256, updated.BridgeSha256));
        var refresh = NteOverseasRegion.Global209Refresh;
        Check(NteOverseasRegion.Resolve(NteHostRegion.Global, refresh.ImageSha256.ToLowerInvariant(), refresh.BridgeSha256) == refresh);
        Check(refresh.Protocol == NteSdkProtocol.Overseas209 && refresh.Sdk.ConfigurationKeyRva == 0x1014A78);
        Check(refresh.Sdk.ConfigurationKeyStorage == NteOverseasKeyStorage.Xor5ARaw16);
        Check(refresh.Sdk.DeviceStatisticsVersion == "4.226.0" && refresh.BridgeSha256 != updated.BridgeSha256);
        Reject(() => NteOverseasRegion.Resolve(NteHostRegion.Global, refresh.ImageSha256, updated.BridgeSha256));
        Reject(() => NteOverseasRegion.Resolve(NteHostRegion.Global, updated.ImageSha256, refresh.BridgeSha256));
        Reject(() => NteOverseasRegion.Resolve(NteHostRegion.Taiwan, refresh.ImageSha256, refresh.BridgeSha256));
        var cn166 = NteCnSdkCompatibility.Resolve(
            "19160814B9C544C884A162BE4D6D8F9887A93C4D6CAE08140070FA22FAC50939",
            "9231743B73291749A7DB951771074F72B18CF73DC1422037064772415A89280D");
        Check(cn166.Protocol == NteSdkProtocol.Cn209);
        Reject(() => NteCnSdkCompatibility.Resolve(
            "19160814B9C544C884A162BE4D6D8F9887A93C4D6CAE08140070FA22FAC50939",
            "AC9D9551810264594082BBD1704BCA588220DA087F4F8FB8600C41F0135E38C4"));
        Reject(() => NteCnSdkCompatibility.Resolve(
            "AF1C6D0DFF6B466E9ED0E1E1565DC26F72C4A1149151A53E749832226AB4FB1F",
            "9231743B73291749A7DB951771074F72B18CF73DC1422037064772415A89280D"));
        var options = new NteHostLaunchOptions(@"D:\测试 Client", "-example=\"two words\"", Region: NteHostRegion.Global);
        Check(NteHostLaunchOptions.Parse(options.ToArguments()) == options);
        Reject(() => NteHostLaunchOptions.Parse(["--game-root", options.GameRoot, "--region", "bad"]));
        var plan = new NteOverseasLaunchPlan(options.GameRoot,
            Path.Combine(options.GameRoot, NteRegionDefinition.GameExecutableRelativePath), options.GameArguments, options.Region);
        Dictionary<string, string> environment = new()
        {
            ["ArcGameAppId"] = "3000001", ["ArcProcessId"] = "1234", ["ArcMoblieNotify"] = "1234",
            ["anchor_w"] = "1", ["anchor_v"] = "2", ["ArcMId"] = "3", ["ArcMMId"] = "4"
        };
        var start = plan.CreateStartInfo("TouchUILaunch.Fixture", "00112233445566778899aabbccddeeff", environment);
        Check(!start.UseShellExecute && start.RedirectStandardOutput && start.RedirectStandardError);
        Check(start.Environment["ArcGameMobileSdkType"] == "2" && start.Environment["ArcGameAppId"] == "3000001");
        Check(start.WorkingDirectory == Path.Combine(options.GameRoot, "Client"));
        string fixtureRoot = Path.Combine(Path.GetTempPath(), "TouchUILaunch.NTE.Layout." + Guid.NewGuid().ToString("N"));
        try
        {
            string legacy = Path.Combine(fixtureRoot, NteRegionDefinition.GameExecutableRelativePath);
            Directory.CreateDirectory(Path.GetDirectoryName(legacy)!); File.WriteAllBytes(legacy, []);
            Check(NteGameLayout.Resolve(fixtureRoot).GameExecutable == legacy);
            foreach (string edition in new[] { "hd", "uhd" })
            {
                string executable = Path.Combine(fixtureRoot, edition, NteRegionDefinition.GameExecutableRelativePath);
                Directory.CreateDirectory(Path.GetDirectoryName(executable)!); File.WriteAllBytes(executable, []);
                var selectedOptions = options with { GameRoot = fixtureRoot, GameExecutable = executable };
                Check(NteHostLaunchOptions.Parse(selectedOptions.ToArguments()) == selectedOptions);
                var layout = NteGameLayout.Resolve(fixtureRoot, selectedOptions.GameExecutable);
                Check(layout.GameExecutable == executable && layout.ClientDirectory == Path.Combine(fixtureRoot, edition, "Client"));
                var selectedPlan = new NteOverseasLaunchPlan(fixtureRoot, executable, options.GameArguments, options.Region);
                var selectedStart = selectedPlan.CreateStartInfo("TouchUILaunch.Fixture", "00112233445566778899aabbccddeeff", environment);
                Check(selectedStart.FileName == executable && selectedStart.WorkingDirectory == layout.ClientDirectory);
                Check(selectedStart.Environment["GamePlatformPath"] == Path.Combine(fixtureRoot, "NTEGlobal"));
                Reject(() => NteGameLayout.Resolve(fixtureRoot));
            }
            Reject(() => NteGameLayout.Resolve(fixtureRoot, Path.Combine(fixtureRoot, "outside", NteRegionDefinition.GameExecutableRelativePath)));
            Reject(() => NteGameLayout.Resolve(fixtureRoot, Path.Combine(fixtureRoot, "hd", "HTGame.exe")));
            Reject(() => NteHostLaunchOptions.Parse(["--game-root", fixtureRoot, "--game-executable", "relative.exe"]));
            string hd = Path.Combine(fixtureRoot, "hd", NteRegionDefinition.GameExecutableRelativePath);
            string uhd = Path.Combine(fixtureRoot, "uhd", NteRegionDefinition.GameExecutableRelativePath);
            void WriteConfig(string edition, string xml)
            {
                string dir = Path.Combine(fixtureRoot, NteRegionDefinition.CnLauncherDirectory, "UserData", "Patcher", edition, "PatcherSDK");
                Directory.CreateDirectory(dir);
                File.WriteAllText(Path.Combine(dir, "config.xml"), xml);
            }
            string VersionFor(string? executable) =>
                ProbeEnvironment.ResolveInstalledVersion(fixtureRoot, NteRegionDefinition.CN, executable);

            WriteConfig("", "<config><LocalBranch>PC_160_FHD</LocalBranch></config>");
            WriteConfig("hd", "<config><LocalBranch>PC_160_HD</LocalBranch><!--<ResVersion>1.5.5</ResVersion>--><ResVersion> 1.6.6 </ResVersion></config>");
            Check(VersionFor(hd) == "1.6.6");
            Reject(() => VersionFor(null));
            Reject(() => VersionFor(legacy));
            Reject(() => VersionFor(uhd));
            WriteConfig("uhd", "<config><LocalBranch>PC_160_UHD</LocalBranch><ResVersion>1.6.7</ResVersion></config>");
            WriteConfig("", "<config><LocalBranch>PC_160</LocalBranch><ResVersion>1.6.5</ResVersion></config>");
            Check(VersionFor(uhd) == "1.6.7" && VersionFor(legacy) == "1.6.5" && VersionFor(hd) == "1.6.6");
            File.WriteAllText(Path.Combine(fixtureRoot, ".collapse_nte_config"), "GameVersion=1.4.1");
            foreach (string xml in new[]
            {
                "<config/>",
                "<config><Extra><ResVersion>1.6.4</ResVersion></Extra></config>",
                "<config><LocalBranch>PC_160_UHD</LocalBranch><ResVersion>1.6.7</ResVersion></config>",
                "<config><ResVersion>0.0.0</ResVersion></config>",
                "<config><ResVersion>1.6.5</ResVersion><ResVersion>1.6.6</ResVersion></config>",
                "<!DOCTYPE config><config><ResVersion>1.6.5</ResVersion></config>",
                "<config><ResVersion>1.6.5</ResVersion>"
            })
            {
                WriteConfig("hd", xml);
                Reject(() => VersionFor(hd));
            }

            void VerifyArguments(string[] args, int status, string detail)
            {
                using var errors = new StringWriter();
                Check(VerifyInstallation(args, TextWriter.Null, errors) == status &&
                    errors.ToString().Contains(detail, StringComparison.Ordinal));
            }
            foreach (string region in new[] { "CN", "Global" })
            {
                VerifyArguments(["--verify-installation", fixtureRoot, region], 1, "--game-executable");
                VerifyArguments(["--verify-installation", fixtureRoot, region, "--game-executable", hd], 1, "SDK profile");
                VerifyArguments(["--verify-installation", fixtureRoot, region, "--game-executable", "relative"], 2, "Usage");
                VerifyArguments(["--verify-installation", fixtureRoot, region, "--game-executable",
                    Path.Combine(fixtureRoot, "outside", "HTGame.exe")], 1, "client layout");
            }
            VerifyArguments(["--verify-installation", fixtureRoot, "Unknown"], 2, "Usage");
            VerifyArguments(["--verify-installation", fixtureRoot, "Global", "--game-executable"], 2, "Usage");
            File.Delete(legacy);
            Reject(() => NteGameLayout.Resolve(fixtureRoot, legacy));
            File.Delete(hd);
            Check(VersionFor(null) == "1.6.7");
        }
        finally { Directory.Delete(fixtureRoot, true); }
        environment.Remove("anchor_w");
        Reject(() => plan.CreateStartInfo("TouchUILaunch.Fixture", "00112233445566778899aabbccddeeff", environment));
        Check(!NteLoginPreferences.DefaultPath.Contains("Collapse", StringComparison.OrdinalIgnoreCase));
        Check(!OverseasAccountStore.DirectoryFor(global).Contains("Collapse", StringComparison.OrdinalIgnoreCase));
        Console.WriteLine($"PASS: {checks} SDK integration checks; build {NteHostStartupDiagnostics.BuildId}; no game, network or account access.");
        return 0;
    }

    internal static int VerifyInstallation(string[] args, TextWriter output, TextWriter error)
    {
        if (args.Length is not (3 or 5) || args[0] != "--verify-installation" ||
            string.IsNullOrWhiteSpace(args[1]) || args[2] is not ("CN" or "Global" or "Taiwan") ||
            (args.Length == 5 && (args[3] != "--game-executable" || !Path.IsPathFullyQualified(args[4]))))
        {
            error.WriteLine("Usage: --verify-installation <root> CN|Global|Taiwan [--game-executable <absolute HTGame.exe>]");
            return 2;
        }

        string stage = "client layout";
        try
        {
            string root = Path.GetFullPath(args[1]);
            var region = Enum.Parse<NteHostRegion>(args[2]);
            var layout = NteGameLayout.Resolve(root, args.Length == 5 ? args[4] : null);
            stage = "SDK profile";
            string protocol;
            if (region == NteHostRegion.CN)
            {
                var selected = NteCnSdkCompatibility.LoadAsync(root, layout.GameExecutable).GetAwaiter().GetResult();
                protocol = selected.Profile.ProtocolVersion;
            }
            else
            {
                var options = new NteHostLaunchOptions(root, Region: region, GameExecutable: layout.GameExecutable);
                _ = NteOverseasLaunchPlan.Create(options);
                using var config = NteOverseasApplicationConfiguration.Load(root, region);
                protocol = config.Region.Protocol.Version;
            }
            stage = "resource version";
            string version = ProbeEnvironment.ResolveInstalledVersion(root, NteRegionDefinition.From(region), layout.GameExecutable);
            string edition = layout.Edition.Length == 0 ? "default" : layout.Edition;
            output.WriteLine($"PASS: installed {region} SDK {protocol}; client {edition}; resource version {version}; no vendor code or authentication executed.");
            return 0;
        }
        catch (NteGameLayout.AmbiguousClientException)
        {
            error.WriteLine("FAIL: multiple NTE clients installed. Specify --game-executable <absolute HTGame.exe>.");
        }
        catch (NteCnLaunchException ex) { error.WriteLine("FAIL: installed CN SDK profile: " + ex.Key); }
        catch (NteGlobalLaunchException ex) { error.WriteLine($"FAIL: installed {args[2]} SDK profile: {ex.Key}"); }
        catch (Exception ex) when (ex is InvalidDataException or IOException or UnauthorizedAccessException or
            ArgumentException or FormatException or System.Security.Cryptography.CryptographicException)
        {
            error.WriteLine($"FAIL: installed {args[2]} {stage}: {ex.GetType().Name}");
        }
        return 1;
    }

    internal static int OwnedChild(string executable, string folder, string report)
    {
        ProcessStartInfo start = new(executable)
        {
            UseShellExecute = false, WorkingDirectory = folder,
            RedirectStandardOutput = true, RedirectStandardError = true,
            // This leaf is a short-lived console fixture. Avoid a default
            // terminal handoff while retaining the redirected test streams.
            CreateNoWindow = true
        };
        foreach (string arg in new[] { "--fixture", "normal", folder, report }) start.ArgumentList.Add(arg);
        start.Environment["TouchUILaunch.ManagedFixture"] = "Unicode 中文";
        using var child = Process.Start(start) ?? throw new InvalidOperationException("Fixture process missing.");
        Task output = child.StandardOutput.ReadToEndAsync(), error = child.StandardError.ReadToEndAsync();
        if (!child.WaitForExit(30000)) { child.Kill(true); throw new TimeoutException(); }
        Task.WaitAll(output, error);
        return child.ExitCode;
    }
}
