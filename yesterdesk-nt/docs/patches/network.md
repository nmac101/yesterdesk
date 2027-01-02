# network: Networking (connections, drives, shares, accounts, access rights)

These patches do two things:

- Some patches connect Windows XP's "ネットワーク ドライブの割り当て" (Map Network Drive), "共有" (Sharing) tab and "ユーザー アカウント" (User Accounts) to Linux (Samba and Linux accounts), and make file access rights match Linux permissions.
- Other patches connect "ネットワーク接続" (Network Connections) and the TCP/IP settings of Windows XP, ReactOS, Windows 7 and Windows 2000 to the Linux network interfaces.

## `mpr-persistent-connections`

Scope: every program (no opt-in)

mpr: reconnects remembered network drives and answers UNC (Universal Naming Convention) names.

It also passes `CONNECT_INTERACTIVE` connections to the network provider.

- `WNetGetConnection` and `WNetGetUniversalName` give `ERROR_CONNECTION_UNAVAIL` for a remembered drive that is not connected.
- They give `ERROR_NOT_CONNECTED` for a free drive letter, and `ERROR_BAD_DEVICE` for a name that is not a drive.
- `WNetGetConnectionA` also returns remote names of more than 260 characters.

Source: LunaticOS 0171

## `mpr-external-connect-dialogs`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

mpr: "Map Network Drive" and "Disconnect" show the dialogs of XP's mprui.dll.

It also uses the unprefixed names of Windows 2000's mprui.dll.

Before: these were stubs, and nothing happened.

Source: LunaticOS 0172

## `credui-credential-control`

Scope: every program (no opt-in)

credui: `CredUIInitControls` registers the credential control (the user name and password fields).

Before: "別のユーザー名で接続" (Connect using a different user name) could not open.

Source: LunaticOS 0173

## `mpr-network-browsing`

Scope: every program (no opt-in)

mpr: lets the XP shell browse the computers and shared folders of a network provider (`WNetGetProviderTypeW` and others).

Before: "ワークグループのコンピュータを表示する" (View workgroup computers) could not open.

Source: LunaticOS 0175

## `netapi32-local-shares`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), when there is a provider

netapi32: passes the functions for this computer's shares (`NetShareAdd` and others) to the registered share provider (`linuxshare.dll`, Samba usershare).

With this patch, the user can share a folder from XP's "共有" (Sharing) tab.

Source: LunaticOS 0176

## `hnetcfg-no-firewall-services`

Scope: every program (no opt-in)

hnetcfg: answers that every service is enabled, because Wine has no firewall.

Before: every item on the "共有" (Sharing) tab was grayed out.

Source: LunaticOS 0177

## `advapi32-effective-rights`

Scope: every program (no opt-in)

advapi32: implements `GetEffectiveRightsFromAclW`.

With it, the state of "ネットワーク ユーザーによるファイルの変更を許可する" (Allow network users to change my files) can be determined.

Before: the function was a stub.

`GetEffectiveRightsFromAclA` gives the same answer as `GetEffectiveRightsFromAclW`. Before, it gave every trustee every right.

Source: LunaticOS 0178

## `netapi32-local-accounts`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), when there is a provider

netapi32: passes the functions for this computer's accounts (`NetUserAdd` and others) to the registered account provider (`linuxaccounts.dll`, Linux users).

XP's "ユーザー アカウント" (User Accounts) uses these functions.

Source: LunaticOS 0179

## `advapi32-local-account-names`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), when there is a provider

advapi32: gives names to the provider's accounts through `LookupAccountSidW` and similar functions.

Source: LunaticOS 0181

## `control-external-userpasswords2`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

control: `control userpasswords2` opens XP's "ユーザー アカウント" (User Accounts).

Source: LunaticOS 0182

## `control-external-shell-folders`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

control: in sessions of the XP, ReactOS and Windows 2000 shells, `control` and `control printers` typed in "ファイル名を指定して実行" (Run) open the shell's Control Panel and "プリンタと FAX" (Printers and Faxes).

How it works: control passes the folder path to `explorer.exe`. The path reaches the shell's explorer through `explorer-external-folder-shell`.

Before: each of the two commands either opened Wine's Control Panel or opened nothing.

Other behavior:

- The patch does not change `control printers` on Windows 7 (Devices and Printers). This was fixed during the check made when the change was imported.
- In the XP shell, applets such as `control desk.cpl` also open with `C:\windows\rundll32.exe` and XP's shell32, the same as in the XP shell on Windows. Before, Wine's 64-bit desk.cpl opened (LunaticOS 0210).
- In the Windows 2000 shell, applets open with `C:\win2k\win2k-rundll32.exe` and Windows 2000's shell32.

## `advapi32-inheritance-source`

Scope: every program (no opt-in)

advapi32: adds `GetInheritanceSourceW` and `FreeInheritedFromArray`.

Before: the "共有" (Sharing) tab could not open for a folder that only its owner can open.

A folder also inherits the entries for files only. Their generation gap is the number of folders up, and not -1.

Source: LunaticOS 0183

## `server-external-folder-admins`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), XP sessions

server: in XP sessions, also puts Administrators in the DACL (discretionary access control list) of the user's own folders.

Before: a folder that the user had stopped sharing could not be shared again.

Source: LunaticOS 0184

## `server-external-home-closed`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), XP sessions

server: in XP sessions, does not accept a DACL that opens the home folder ("マイ ドキュメント", My Documents) to other people.

Source: LunaticOS 0185

## `advapi32-dacl-protection`

Scope: every program (no opt-in)

advapi32: a DACL that was protected with `SetSecurityInfo` stays protected, and inherited entries are not added on top of it.

Source: LunaticOS 0186

## `server-external-unix-rights`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), XP sessions

server: in XP sessions, applies XP access rights (DACLs) to Linux POSIX ACLs (access control lists) and file modes, and builds XP DACLs from the Linux permissions.

What the text on the "共有" (Sharing) tab says therefore also applies to Linux programs.

Source: LunaticOS 0187

## `advapi32-tree-reset-security`

Scope: every program (no opt-in)

advapi32: implements `TreeResetNamedSecurityInfoW`.

With it, "このフォルダをプライベートにする" (Make this folder private) reaches the files inside the folder.

Before: the function was a stub that only returned success.

Source: LunaticOS 0188

## `server-external-shown-lists`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), XP sessions

server: in XP sessions, shows a saved DACL only while it matches the Linux permissions.

Before: the old DACL was still visible after a `chmod`.

Source: LunaticOS 0189

## `advapi32-external-inherit-walk`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), XP sessions

advapi32: in XP sessions, also applies a folder's new permissions to the files and folders inside it.

Source: LunaticOS 0190

## `iphlpapi-dhcp-enabled-from-tcpip-parameters`

Scope: changes only prefixes (Wine prefixes) that have the value (the ReactOS shell's prefix)

iphlpapi: answers `DhcpEnabled` of `GetAdaptersInfo` from the adapter's TCP/IP settings, the same as Windows does.

- The setting is `EnableDHCP` in `Tcpip\Parameters\Interfaces\{GUID}`.
- If there is no value, the answer is TRUE, as before.

Before: the answer was always TRUE, and ReactOS's TCP/IP screen always showed "自動的に取得する" (Obtain automatically).

## `setupapi-reactos-network-adapters`

Scope: the ReactOS shell, in sessions that have the settings helper

setupapi: in ReactOS shell sessions, when a program enumerates the network adapter class (or all classes), setupapi turns the Linux Ethernet and wireless interfaces into devices of the same form as the devices that the Windows class installer makes.

- The device data is `Enum\Root\NET`, `NetCfgInstanceId` in the driver key, the connection name and the TCP/IP settings.
- The data comes from `adapters` of the settings helper.
- setupapi waits for changes to the TCP/IP settings and passes the settings of the changed adapter to the NetworkManager profile (`ipv4-set`).

Before: ReactOS's Network Connections was empty.

## `setupapi-win7-network-components`

Scope: all the new functions apply to every program. The adapter keys apply to the ReactOS and Windows 7 shells. The bindings apply to the Windows 7 shell.

setupapi: provides `pSetupLoadIndirectString`, device class image lists and icons (from `IconPath`), `SetupDiGetDeviceInfoListClass` and other functions.

`pSetupLoadIndirectString` works as follows:

- For `@inf,%str%;DEFAULT`, it takes the string from the translation in `DriverStore\LANGUAGE\INF_loc`.
- For `@module,-id`, it takes the module's string.
- Its return values and errors are as measured on Windows 7.

Behavior in Windows 7 sessions:

- setupapi writes the same values as Windows 7 (`ComponentId`, interface type, bindings) to the driver keys of the adapters from `setupapi-reactos-network-adapters`.
- When an adapter changes, setupapi deletes the bindings (`Control\Network\Config`) so that netcfgx.dll builds them again.
- Before it reads the adapters again, setupapi passes the pending settings to NetworkManager.

Before: the connection's properties had no components, and the TCP/IP properties did not open.

## `setupapi-xp-network-adapters`

Scope: the XP, ReactOS, Windows 7 and Windows 2000 shells

setupapi: in XP shell sessions too, writes the network adapter devices of `setupapi-reactos-network-adapters`, and writes the driver key values that XP's netcfgx.dll reads.

- The values are `Export` in `Linkage`. The only upper binding is TCP/IP. Windows 2000 is the same.
- The connection name is XP's "ローカル エリア接続" (Local Area Connection).
- setupapi keeps the device's `ConfigFlags`. A disabled connection stays disabled until the profile becomes enabled.
- When the settings helper could not produce the list, setupapi does not delete the devices.

## `rasdlg-win7-manual-dial`

Scope: every program (new functions only)

rasdlg: provides `RasUserGetManualDial` (answers that manual dialing is not used, the same as for an administrator), `RasUserEnableManualDial` and `RasUserPrefsDlg`.

Before: netshell.dll of Windows 7's Network Connections imports these functions, and it stopped when opened.

## `combase-local-server-in-process`

Scope: classes that have the value (the netman.dll classes in the Windows 7 prefix)

combase: a class that has `LocalServerInProcess` in `InprocServer32` is created inside the process, even when the caller asks for it as a local server.

Reason: Windows 7's Network Connections asks for the connection manager of a service, and the prefix does not have that service.

## `netman-win7-connections`

Scope: programs that use netman.dll (Windows 7's Network Connections)

netman: the connection manager and the LAN connection manager enumerate the LAN (local area network) connections of the network adapters (the Linux interfaces from `setupapi-win7-network-components`).

netman provides:

- `INetConnection` (name, state, properties)
- `INetLanConnection` (device GUID)
- creation of LAN connections
- those interfaces in netcon.idl

Before: netman.dll did not have the classes, and Windows 7's Network Connections was empty.

## `iphlpapi-win7-internal-store`

Scope: every program (new functions only)

iphlpapi: provides the `Internal*` functions that Windows 7's tcpipcfg.dll uses, plus `Initialize*Entry` and `ConvertIpv4MaskToLength`.

- The stores of the `Internal*` functions are: 0 the saved settings, 1 the current settings, 2 both. This is as measured on Windows 7.
- The saved settings are the adapter's TCP/IP settings in the registry. `setupapi-win7-network-components` passes them to NetworkManager.

Before: opening the TCP/IP properties stopped.

`InitializeIpForwardEntry` sets `Publish` to TRUE and `SitePrefixLength` to an illegal value, as documented.

## `dnsapi-dhcpcsvc-mswsock-win7-apply`

Scope: every program (new functions only)

dnsapi, dhcpcsvc, mswsock: `DnsQueryConfigDword`, `DnsSetConfigDword`, `DnsResolverOp`, `DhcpHandlePnPEvent` and `MigrateWinsockConfiguration` return success.

The TCP/IP properties call these functions on "OK". The settings themselves go from the registry through `iphlpapi-win7-internal-store`.

## `rpcrt4-inq-server-princ-name`

Scope: every program (new functions only)

rpcrt4: `RpcMgmtInqServerPrincName(A/W)` returns `RPC_S_BINDING_HAS_NO_AUTH`.

Before: the "状態" (Status) of a Windows 7 connection asks the NLA (Network Location Awareness) server through this function, and it stopped.

## `netman-win7-rename`

Scope: netman.dll's LAN connections

netman: "名前の変更" (Rename) of a LAN connection writes the name to `Name` in `Control\Network\{CLASS}\{GUID}\Connection`. This is the same place as on Windows.

Before: "Rename" did nothing.

## `rtutils-tracing-api`

Scope: every program (new functions only)

rtutils: the rest of the tracing API (`TraceDeregister*`, `TracePrintf*`, `TraceVprintfEx*`, `TracePutsEx*`) returns success and writes its output to the rtutils debug channel.

Before: XP's netshell.dll and the 802.1X DLLs import these functions, and they could not load.

## `mprapi-admin-server-connect`

Scope: every program (new functions only)

mprapi: `MprAdminServerConnect` returns `RPC_S_UNKNOWN_IF`.

This is XP's value when there is no Routing and Remote Access service. It was measured on XP.

mprapi also provides `MprAdminServerDisconnect`, `MprConfigServerDisconnect` and `MprConfigBufferFree`. XP's TCP/IP properties call them on "OK".

## `netman-xp-connections`

Scope: netman.dll's LAN connections (the XP form and the characteristics apply only to the XP and Windows 2000 shells)

netman: provides what XP's Network Connections needs:

- The Group Policy class (`{BA126AD8-...}`). It allows every change.
- The information of `INetLanConnection` in the XP form: the check boxes for the notification area icon and for the notification when the connection is limited. netman keeps them in the connection's key.
- The connection characteristic 0x10, which shows the icon.
- The connection points of the connection manager. They notify `INetConnectionNotifySink` of changes of state, address, name and properties, in the order measured on XP. In the Windows 2000 shell, netman passes property changes in the `NETCON_PROPERTIES` form. netman watches the link through `MediaConnectState`.
- "無効にする" (Disable) and "有効にする" (Enable). netman disconnects and connects the Linux interface with the settings helper, and marks the device as disabled.

## `ndis-xp-connection-statistics`

Scope: ndis.sys

ndis.sys: returns the counters, the link speed, the media state and the number of seconds connected through `IOCTL_NDIS_RESERVED7`, which the "状態" (Status) of an XP connection uses.

- The ioctl receives a list of OIDs (object identifiers) and returns a sequence of {OID, size, value}. This form was measured on XP.
- Both ioctls read the current values of the interface.
- ndis.sys runs in the same process as nsiproxy.sys, so it pends the request and answers it from another thread.

## `nsiproxy-link-speed`

Scope: Linux

nsiproxy.sys: reads the link speed of an interface from `/sys/class/net/INTERFACE/speed`.

Before: there was no speed on Linux.

## `ndis-netbt-devices`

Scope: ndis.sys

ndis.sys: creates a NetBIOS over TCP/IP (NetBT) device (`\Device\NetBT_Tcpip_{GUID}`) for each interface, and returns success for the requests that XP's "修復" (Repair) sends: flush the name cache (0x210078), and release and re-register the names (0x2100cc).

Wine has no NetBIOS names, so there is nothing to do for these requests.

Before: the device did not exist, and "Repair" stopped at "NetBT の消去" (Purge NetBT).

## `iphlpapi-flush-ip-net-table`

Scope: `FlushIpNetTable` in shell sessions

iphlpapi: in shell sessions, `FlushIpNetTable` deletes the IPv4 neighbors of the Linux interface through the settings helper (`settings neigh-flush`).

- polkit runs the root helper after the administrator's password is entered.
- If the request is refused, the function returns `ERROR_ACCESS_DENIED`.

Before: the function was a stub, and XP's "修復" (Repair) stopped at "ARP キャッシュの消去" (Clear ARP cache). ARP means Address Resolution Protocol.

## `dhcpcsvc-repair-renew`

Scope: dhcpcsvc.dll

dhcpcsvc: `DhcpAcquireParameters(ByBroadcast)` renews the DHCP (Dynamic Host Configuration Protocol) lease, and `DhcpStaticRefreshParams` returns success.

- To renew the lease, dhcpcsvc reconnects the NetworkManager device with `device NAME renew` of the settings helper.
- Linux does not register names dynamically in DNS (Domain Name System).

Before: XP's "修復" (Repair) called these stubs, and the shell exited.

## `dhcpcsvc-notify-config-change`

Scope: dhcpcsvc.dll

dhcpcsvc: `DhcpNotifyConfigChange(Ex)` and `DhcpFallbackRefreshParams` return success.

XP's TCP/IP properties notify DHCP with these functions when they apply a new address. NetworkManager obtains the address by itself.

Before: the functions were stubs, the call stopped, and XP asked for a restart.

## `tcpip-driver`

Scope: the Tcpip service of every prefix

tcpip.sys: installs a TCP/IP driver that does nothing as the Tcpip service (automatic start, in the same winedevice as NDIS and nsiproxy).

Wine's TCP/IP is the host's TCP/IP.

Reason: when this driver was not running, XP's TCP/IP properties asked for a restart for a new address.

## `dnsrslvr-dns-client-service`

Scope: the Dnscache service of every prefix

dnsrslvr: provides the DNS Client service (Dnscache; automatic start, in the same svchost as W32Time and others).

The service only runs and accepts STOP and PARAMCHANGE. The host resolves names.

Reason: without this service, XP's TCP/IP properties asked for a restart for a new address.

Evidence: we confirmed on XP SP3 that stopping DNS Client does not make XP ask for a restart.

## `netprofm-win7-private-list-manager`

Scope: the class registration applies only to the Windows 7 shell (the fixes on the public side apply to all shells)

netprofm: provides, in-process, Windows 7's private Network List Manager ({A47979D2-...}, `_INetworkListManager`).

- The class, interface and method names come from Microsoft's public symbols. The values were measured on Windows 7.
- netprofm builds networks from the Linux interfaces. It identifies a network by the gateway's MAC address and the DNS suffix. The names are "ネットワーク" (Network) and "識別されていないネットワーク" (Unidentified network).
- netprofm keeps the networks in the NetworkList profiles, the same as Windows.
- netprofm checks every 3 seconds and sends events. When something changes, it makes the open Network and Sharing Center refresh, the same as F5 does.
- The icons (such as the bench icon from pnidui.dll) and the property bags have the same form as on Windows.
- netprofm also adds property bags to the public networks. `GetNetwork` returns NULL on failure.

With this patch, the map and the networks of the Network and Sharing Center and the network icon in the notification area appear.

## `netman-static-client-security`

Scope: the Windows 7 shell (the class is registered only for Windows 7)

netman: also puts `IClientSecurity` on the connection point container, the connection point and the enumerator.

The objects are in-process, so `IClientSecurity` changes nothing.

Before: RasMM.dll of the network flyout (VAN.dll) stopped because `IClientSecurity` was missing.

## `ndis-query-selected-stats`

Scope: every program (no opt-in)

ndis.sys: answers `IOCTL_NDIS_QUERY_SELECTED_STATS`, which the "状態" (Status) of a Windows 2000 connection uses, in the same form as `IOCTL_NDIS_RESERVED7` of `ndis-xp-connection-statistics`.

- The form is a sequence of `NDIS_STATISTICS_VALUE` from ntddndis.h.
- The caller asks for the same 14 OIDs as XP does. We confirmed this with a trace.

Before: the request failed, and the "Status" window did not appear.

## `netcfgx-class-installer`

Scope: every program (no opt-in)

netcfgx: provides `NetClassInstaller` and `NetPropPageProvider`.

- `NetClassInstaller` leaves every request to SetupAPI's default handling (`ERROR_DI_DO_DEFAULT`).
- `NetPropPageProvider` adds no pages.

Before: a Windows 2000 prefix writes this name as the class installer of the network class (the same as Windows does). When a 64-bit process called it for the devices of the Linux interfaces, the process stopped at Wine's stub, and the prefix update stopped too.

## `wlanapi-win7-wireless-networks`

Scope: the Windows 7 shell (wlanhlp, nlaapi and wlansvc are always present)

wlanapi, wlanhlp, nlaapi, wlansvc: provide the wireless list of the network flyout (signal strength, whether the network is protected), refresh of the list, connect, disconnect, and "自動的に接続する" (Connect automatically).

How it works:

- The list and the operations go through the settings helper (`wifi-list`, `wifi-scan`, `wifi-connect`, `wifi-disconnect`, `wifi-autoconnect`), which uses NetworkManager.
- wlanapi asks for the key with the screen and the text of Windows 7's wlandlg.dll. wlanapi passes the key to the helper in a file that only the user can read.
- wlanhlp.dll and nlaapi.dll (whether an adapter is connected) have only the features that the Windows 7 DLLs call.
- wlansvc is a service that only runs. The list requires the service to be running. It is in the same svchost as Dnscache.

## `wlanapi-win7-connection-state`

Scope: the Windows 7 shell

wlanapi: reads the wireless interfaces and the active connection (name, quality, signal strength, channel) from the Linux wireless ioctls, checks them every 3 seconds, and notifies changes (`WlanRegisterNotification`).

Before: when the machine was connected only by wireless, the network icon in the notification area had a red ×.

## `wine-inf-lanmanserver-automatic`

Scope: every program (no opt-in)

wine.inf: `LanmanServer` has start type 2 (automatic), as in Windows.

Before: 3 (manual). The Windows 7 Explorer shows "Share with" only if this service runs.

## `srvcli-share-forwarders`

Scope: every program (no opt-in)

srvcli: `NetShareSetInfo`, `NetServerSetInfo` and `NetConnectionEnum` are forwarded to netapi32.

Before: a call ended the program. Windows 7's File Sharing window made the share and then ended.

Evidence: the window says "Your folder is shared."

## `netapi32-services-and-server`

Scope: every program (no opt-in)

netapi32, wkscli: `NetServiceEnum`, `NetServiceGetInfo`, `NetServiceControl`, `NetServiceInstall` and `NetWkstaTransportEnum` exist, and more information levels of `NetUserModalsGet`, `NetWkstaGetInfo` and `NetServerGetInfo`. An empty server name is this computer.

Before: `net start`, `net user`, `net accounts` and `net config` of Microsoft's `net.exe` failed.

## `mpr-net-use`

Scope: every program (no opt-in)

mpr: answers what `net use` of Microsoft's `net.exe` asks for.

Before: `net use` failed.

## `iphlpapi-tables-of-the-tools`

Scope: every program (no opt-in)

iphlpapi: has the private functions that Microsoft's `netstat`, `ping`, `netsh` and `ipconfig` import. `GetAdaptersAddresses` sets `IP_ADAPTER_DHCP_ENABLED` and gives the real lease.

Before: the flag was never set, and each address had a made-up lease of 60000 s.

## `setupapi-dhcp-lease`

Scope: every program (no opt-in)

setupapi: writes the DHCP server, name servers, domain and lease to `Tcpip\Parameters\Interfaces\{GUID}`. They come from `yesterdesk-nt`'s settings helper (`ipv4-get`).

Before: XP's `ipconfig` said "Autoconfiguration IP Address".

## `ndis-interfaces-of-adapters`

Scope: every program (no opt-in)

ndis.sys: each adapter has its key under `Tcpip\Parameters\Interfaces`, and NetBT answers the question for the WINS servers.

Before: XP's `ipconfig` failed.

## `netman-names-from-guids`

Scope: every program (no opt-in)

netman: `HrLanConnectionNameFromGuidOrPath` and `HrPnpInstanceIdFromGuid` exist. XP's `ipconfig` and `netsh` use them.

## `dnsapi-query-config`

Scope: every program (no opt-in)

dnsapi: `DnsQueryConfigAllocEx` and `DnsFreeConfigStructure` exist, and `DnsFlushResolverCache` succeeds (nothing is cached).

Before: `ipconfig /all` crashed.

## `inetmib1-arp-table`

Scope: every program (no opt-in)

inetmib1: the ARP table is indexed by interface and address, sorted.

Before: `arp -a` showed wrong rows.
