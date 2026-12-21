/*
 * Daemonarchy Linux Driver KBI — Wireless / Net80211 / Unified Device Property Facet
 * Target Linux 6.12 LTS drivers: brcmfmac (MacBook / Raspberry Pi), iwlwifi.
 * Bridges missing Linux 6.12 linux/property.h + cfg80211/mac80211 ops onto FreeBSD net80211.
 */
#ifndef DAEMONARCHY_LINUXDRV_NET80211_H
#define DAEMONARCHY_LINUXDRV_NET80211_H

#include "linuxdrv_core.h"

#define DAEMONARCHY_LINUXDRV_NET80211_KBI_VERSION 1

struct linuxdrv_sk_buff;
struct linuxdrv_net_device;
struct linuxdrv_wiphy;

struct linuxdrv_sk_buff *linuxdrv_netdev_alloc_skb(struct linuxdrv_net_device *dev,
                                                   unsigned int length);
void linuxdrv_dev_kfree_skb_any(struct linuxdrv_sk_buff *skb);
int linuxdrv_register_netdev(struct linuxdrv_net_device *dev);
void linuxdrv_unregister_netdev(struct linuxdrv_net_device *dev);
struct linuxdrv_wiphy *linuxdrv_wiphy_new_nm(const void *ops, int sizeof_priv,
                                             const char *requested_name);
int linuxdrv_wiphy_register(struct linuxdrv_wiphy *wiphy);
void linuxdrv_wiphy_unregister(struct linuxdrv_wiphy *wiphy);
int linuxdrv_device_property_read_string(struct linuxdrv_device *dev, const char *propname,
                                         const char **val);
int linuxdrv_device_property_read_u32(struct linuxdrv_device *dev, const char *propname,
                                      uint32_t *val);

#endif /* DAEMONARCHY_LINUXDRV_NET80211_H */
