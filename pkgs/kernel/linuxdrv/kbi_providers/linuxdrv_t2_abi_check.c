/*- SPDX-License-Identifier: BSD-2-Clause
 * Compile with the pinned upstream Linux headers, never as kernel source.
 * This checks measured numeric ABI facts without importing Linux definitions.
 */
#include <linux/srcu.h>
#include <linux/hrtimer.h>
#include <linux/slab.h>
#include <linux/idr.h>
#include <linux/gfp.h>
#include <linux/pci.h>
#include <linux/interrupt.h>
#include <linux/fs.h>
#include <linux/device/class.h>
#include <linux/dma-mapping.h>
#include <linux/dmapool.h>
#include <linux/scatterlist.h>
#include <linux/vmalloc.h>
#include <sound/core.h>
#include <sound/pcm.h>
#include <linux/completion.h>
#include <linux/timer.h>
#include <linux/workqueue.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/moduleparam.h>
#include <linux/bug.h>
#include <linux/ratelimit_types.h>
#include <linux/uaccess.h>
#include <linux/dynamic_debug.h>
#include <linux/fortify-string.h>
#include <linux/dev_printk.h>
#include <asm/alternative.h>
#include "linuxdrv_abi_6_12_6_x86_64.h"
_Static_assert(sizeof(kmalloc_caches)==448 && NR_KMALLOC_TYPES==4 && KMALLOC_SHIFT_HIGH==13 && KMALLOC_SHIFT_LOW==3, "kmalloc cache table");
_Static_assert(KMALLOC_NORMAL==0 && KMALLOC_RECLAIM==1 && KMALLOC_DMA==2 && KMALLOC_CGROUP==3, "kmalloc types");
_Static_assert(KMALLOC_MAX_SIZE==4194304 && KMALLOC_MAX_CACHE_SIZE==8192 && MAX_PAGE_ORDER==10, "allocation limits");
_Static_assert(__GFP_ZERO==0x100 && __GFP_DIRECT_RECLAIM==0x400 && __GFP_NOWARN==0x2000 && __GFP_NORETRY==0x10000 && __GFP_RETRY_MAYFAIL==0x4000 && ARCH_KMALLOC_MINALIGN==8, "allocation flags/alignment");
_Static_assert(__builtin_types_compatible_p(typeof(&__kmalloc_cache_noprof), void *(*)(struct kmem_cache *, gfp_t, size_t)), "cache allocation ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__kmalloc_large_noprof), void *(*)(size_t,gfp_t)), "large allocation ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__kmalloc_noprof), void *(*)(size_t,gfp_t)), "allocation ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__kvmalloc_node_noprof), void *(*)(size_t,kmem_buckets *,gfp_t,int)), "kvmalloc ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&krealloc_noprof), void *(*)(const void *,size_t,gfp_t)), "reallocation ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&get_free_pages_noprof), unsigned long (*)(gfp_t,unsigned int)), "page allocation ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&free_pages), void (*)(unsigned long,unsigned int)), "page free ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&vmalloc_noprof), void *(*)(unsigned long)), "vmalloc ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&vzalloc_noprof), void *(*)(unsigned long)), "vzalloc ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&kfree), void (*)(const void *)), "kfree ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&kvfree), void (*)(const void *)), "kvfree ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&vfree), void (*)(const void *)), "vfree ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&kmemdup_noprof), void *(*)(const void *,size_t,gfp_t)), "kmemdup ABI");
_Static_assert(SNDRV_PCM_TRIGGER_START==LDRV_ABI_PCM_TRIGGER_START && SNDRV_PCM_TRIGGER_STOP==LDRV_ABI_PCM_TRIGGER_STOP, "PCM trigger commands");
#define SIZE(n,t) _Static_assert(sizeof(struct t) == LDRV_ABI_##n, #n)
#define OFF(n,t,f) _Static_assert(__builtin_offsetof(struct t,f) == LDRV_ABI_##n, #n)
SIZE(PARAM_OPS_SIZE,kernel_param_ops);
OFF(PARAM_OPS_FLAGS,kernel_param_ops,flags);
OFF(PARAM_OPS_SET,kernel_param_ops,set);
OFF(PARAM_OPS_GET,kernel_param_ops,get);
OFF(PARAM_OPS_FREE,kernel_param_ops,free);
SIZE(PARAM_SIZE,kernel_param);
OFF(PARAM_NAME,kernel_param,name);
OFF(PARAM_MODULE,kernel_param,mod);
OFF(PARAM_OPS,kernel_param,ops);
OFF(PARAM_PERM,kernel_param,perm);
OFF(PARAM_LEVEL,kernel_param,level);
OFF(PARAM_FLAGS,kernel_param,flags);
OFF(PARAM_ARG,kernel_param,arg);
_Static_assert(KERNEL_PARAM_OPS_FL_NOARG==LDRV_ABI_PARAM_OPS_NOARG,"parameter no-argument flag");
_Static_assert(__builtin_types_compatible_p(typeof(&param_set_ushort),int (*)(const char *,const struct kernel_param *)),"ushort parameter setter ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&param_get_ushort),int (*)(char *,const struct kernel_param *)),"ushort parameter getter ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&param_set_int),int (*)(const char *,const struct kernel_param *)),"int parameter setter ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&param_get_int),int (*)(char *,const struct kernel_param *)),"int parameter getter ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&param_set_bool),int (*)(const char *,const struct kernel_param *)),"bool parameter setter ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&param_get_bool),int (*)(char *,const struct kernel_param *)),"bool parameter getter ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&param_set_charp),int (*)(const char *,const struct kernel_param *)),"charp parameter setter ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&param_get_charp),int (*)(char *,const struct kernel_param *)),"charp parameter getter ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&param_free_charp),void (*)(void *)),"charp parameter destructor ABI");
_Static_assert(KERNEL_PARAM_FL_UNSAFE==1 && KERNEL_PARAM_FL_HWPARAM==2,"parameter policy flags");
SIZE(IDA_SIZE,ida);
_Static_assert(__builtin_offsetof(struct ida,xa)==0 && __builtin_offsetof(struct xarray,xa_lock)==0 &&
    __builtin_offsetof(struct xarray,xa_flags)==LDRV_ABI_IDA_FLAGS && __builtin_offsetof(struct xarray,xa_head)==LDRV_ABI_IDA_HEAD, "IDA inline layout");
_Static_assert(IDA_INIT_FLAGS==LDRV_ABI_IDA_INIT_FLAGS, "IDA initializer flags");
_Static_assert(__builtin_types_compatible_p(typeof(&ida_alloc_range),int (*)(struct ida *,unsigned,unsigned,gfp_t)), "IDA allocation ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&ida_free),void (*)(struct ida *,unsigned)), "IDA free ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&ida_destroy),void (*)(struct ida *)), "IDA destroy ABI");
SIZE(WAIT_HEAD_SIZE,wait_queue_head);
OFF(WAIT_HEAD_LIST,wait_queue_head,head);
SIZE(WAIT_ENTRY_SIZE,wait_queue_entry);
OFF(WAIT_ENTRY_PRIVATE,wait_queue_entry,private);
OFF(WAIT_ENTRY_FUNC,wait_queue_entry,func);
OFF(WAIT_ENTRY_LIST,wait_queue_entry,entry);
_Static_assert(__builtin_offsetof(struct wait_queue_entry,flags)==0 && WQ_FLAG_EXCLUSIVE==1, "wait flags ABI");
_Static_assert(TASK_RUNNING==0 && TASK_INTERRUPTIBLE==1 && TASK_UNINTERRUPTIBLE==2 && MAX_SCHEDULE_TIMEOUT==0x7fffffffffffffffL, "wait task-state profile");
_Static_assert(__builtin_types_compatible_p(typeof(&__init_waitqueue_head),void (*)(struct wait_queue_head *,const char *,struct lock_class_key *)), "wait-head init ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&init_wait_entry),void (*)(struct wait_queue_entry *,int)), "wait-entry init ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&prepare_to_wait_event),long (*)(struct wait_queue_head *,struct wait_queue_entry *,int)), "wait prepare ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&finish_wait),void (*)(struct wait_queue_head *,struct wait_queue_entry *)), "wait finish ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__wake_up),int (*)(struct wait_queue_head *,unsigned,int,void *)), "wait wake ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&autoremove_wake_function),int (*)(struct wait_queue_entry *,unsigned,int,void *)), "wait autoremove ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&schedule),void (*)(void)), "schedule ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&schedule_timeout),long (*)(long)), "schedule timeout ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&ioread32), unsigned int (*)(const void *)), "ioread32 ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&iowrite32), void (*)(u32, void *)), "iowrite32 ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&memcpy_fromio), void (*)(void *, const volatile void *, size_t)), "memcpy_fromio ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&memcpy_toio), void (*)(volatile void *, const void *, size_t)), "memcpy_toio ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_alloc_attrs), void *(*)(struct device *, size_t, dma_addr_t *, gfp_t, unsigned long)), "dma_alloc_attrs ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_free_attrs), void (*)(struct device *, size_t, void *, dma_addr_t, unsigned long)), "dma_free_attrs ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_set_mask), int (*)(struct device *, u64)), "dma_set_mask ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_set_coherent_mask), int (*)(struct device *, u64)), "dma_set_coherent_mask ABI");
_Static_assert(GFP_KERNEL == 0xcc0 && GFP_ATOMIC == 0x820, "DMA GFP profile");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_pool_create), struct dma_pool *(*)(const char *,struct device *,size_t,size_t,size_t)), "DMA pool create ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_pool_destroy), void (*)(struct dma_pool *)), "DMA pool destroy ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_pool_alloc), void *(*)(struct dma_pool *,gfp_t,dma_addr_t *)), "DMA pool alloc ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_pool_free), void (*)(struct dma_pool *,void *,dma_addr_t)), "DMA pool free ABI");
SIZE(SG_SIZE,scatterlist);
OFF(SG_PAGE,scatterlist,page_link);
OFF(SG_OFFSET,scatterlist,offset);
OFF(SG_LENGTH,scatterlist,length);
OFF(SG_DMA,scatterlist,dma_address);
SIZE(SGT_SIZE,sg_table);
OFF(SGT_SGL,sg_table,sgl);
OFF(SGT_NENTS,sg_table,nents);
OFF(SGT_ORIG,sg_table,orig_nents);
SIZE(PAGE_SIZE_PROFILE,page);
OFF(SG_DMA_LENGTH,scatterlist,dma_length);
OFF(SG_DMA_FLAGS,scatterlist,dma_flags);
_Static_assert(__builtin_types_compatible_p(typeof(&dma_map_page_attrs), dma_addr_t (*)(struct device *, struct page *, size_t, size_t, enum dma_data_direction, unsigned long)), "dma map page ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_unmap_page_attrs), void (*)(struct device *, dma_addr_t, size_t, enum dma_data_direction, unsigned long)), "dma unmap page ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_map_sg_attrs), unsigned int (*)(struct device *, struct scatterlist *, int, enum dma_data_direction, unsigned long)), "dma map SG ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_unmap_sg_attrs), void (*)(struct device *, struct scatterlist *, int, enum dma_data_direction, unsigned long)), "dma unmap SG ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__dma_sync_single_for_cpu), void (*)(struct device *, dma_addr_t, size_t, enum dma_data_direction)), "dma sync CPU ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__dma_sync_single_for_device), void (*)(struct device *, dma_addr_t, size_t, enum dma_data_direction)), "dma sync device ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&sg_alloc_table_from_pages_segment), int (*)(struct sg_table *, struct page **, unsigned int, unsigned int, unsigned long, unsigned int, gfp_t)), "SG from pages ABI");
SIZE(PCI_DRIVER_SIZE,pci_driver);
OFF(PCI_DRIVER_NAME,pci_driver,name);
OFF(PCI_DRIVER_IDS,pci_driver,id_table);
OFF(PCI_DRIVER_PROBE,pci_driver,probe);
OFF(PCI_DRIVER_REMOVE,pci_driver,remove);
SIZE(PCI_DEV_SIZE,pci_dev);
OFF(PCI_DEV_DEVICE,pci_dev,dev);
OFF(PCI_DEV_BUS,pci_dev,bus);
OFF(PCI_DEV_DEVFN,pci_dev,devfn);
OFF(PCI_DEV_VENDOR,pci_dev,vendor);
OFF(PCI_DEV_SUBVENDOR,pci_dev,subsystem_vendor);
OFF(PCI_DEV_SUBDEVICE,pci_dev,subsystem_device);
OFF(PCI_DEV_CLASS,pci_dev,class);
OFF(PCI_DEV_REVISION,pci_dev,revision);
OFF(PCI_DEV_ENABLE_COUNT,pci_dev,enable_cnt);
_Static_assert(__builtin_types_compatible_p(typeof(&pci_get_slot), struct pci_dev *(*)(struct pci_bus *, unsigned int)), "pci_get_slot ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&pci_dev_put), void (*)(struct pci_dev *)), "pci_dev_put ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&pci_request_regions), int (*)(struct pci_dev *, const char *)), "pci_request_regions ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&pci_release_regions), void (*)(struct pci_dev *)), "pci_release_regions ABI");
OFF(PCI_DEV_IRQ,pci_dev,irq);
OFF(PCI_DEV_RESOURCES,pci_dev,resource);
OFF(DEVICE_DRIVER_DATA,device,driver_data);
OFF(DEVICE_DMA_MASK,device,dma_mask);
OFF(DEVICE_COHERENT_DMA_MASK,device,coherent_dma_mask);
SIZE(PCI_BUS_SIZE,pci_bus);
OFF(PCI_BUS_NUMBER,pci_bus,number);
SIZE(RESOURCE_STRUCT_SIZE,resource);
OFF(RESOURCE_START,resource,start);
OFF(RESOURCE_END,resource,end);
OFF(RESOURCE_FLAGS,resource,flags);
OFF(SND_CARD_PRIVATE_FREE,snd_card,private_free);
OFF(SND_PCM_RUNTIME_PRIVATE_FREE,snd_pcm_runtime,private_free);
OFF(SND_PCM_NONATOMIC,snd_pcm,nonatomic);
OFF(SND_PCM_RUNTIME_STATE,snd_pcm_runtime,state);
OFF(SND_PCM_RUNTIME_BOUNDARY,snd_pcm_runtime,boundary);
OFF(SND_PCM_RUNTIME_ACCESS,snd_pcm_runtime,access);
OFF(SND_PCM_RUNTIME_PERIODS,snd_pcm_runtime,periods);
OFF(SND_PCM_STATUS_STATE,snd_pcm_mmap_status,state);
OFF(SND_PCM_STATUS_HW_PTR,snd_pcm_mmap_status,hw_ptr);
OFF(SND_PCM_CONTROL_APPL_PTR,snd_pcm_mmap_control,appl_ptr);
OFF(SND_PCM_CONTROL_AVAIL_MIN,snd_pcm_mmap_control,avail_min);
_Static_assert(__builtin_types_compatible_p(typeof(&_snd_pcm_stream_lock_irqsave), unsigned long (*)(struct snd_pcm_substream *)), "PCM stream lock ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&snd_pcm_stream_unlock_irqrestore), void (*)(struct snd_pcm_substream *, unsigned long)), "PCM stream unlock ABI");
SIZE(SND_CARD_SIZE,snd_card);
OFF(SND_CARD_INDEX,snd_card,number);
OFF(SND_CARD_ID,snd_card,id);
OFF(SND_CARD_DRIVER,snd_card,driver);
OFF(SND_CARD_SHORTNAME,snd_card,shortname);
OFF(SND_CARD_LONGNAME,snd_card,longname);
OFF(SND_CARD_MIXERNAME,snd_card,mixername);
OFF(SND_CARD_PRIVATE_DATA,snd_card,private_data);
SIZE(SND_PCM_SIZE,snd_pcm);
OFF(SND_PCM_CARD,snd_pcm,card);
OFF(SND_PCM_ID,snd_pcm,id);
OFF(SND_PCM_NAME,snd_pcm,name);
OFF(SND_PCM_STREAMS,snd_pcm,streams);
OFF(SND_PCM_PRIVATE_DATA,snd_pcm,private_data);
SIZE(SND_PCM_STR_SIZE,snd_pcm_str);
OFF(SND_PCM_STR_SUBSTREAM,snd_pcm_str,substream);
SIZE(SND_PCM_SUBSTREAM_SIZE,snd_pcm_substream);
OFF(SND_PCM_SUBSTREAM_PCM,snd_pcm_substream,pcm);
OFF(SND_PCM_SUBSTREAM_NUMBER,snd_pcm_substream,number);
OFF(SND_PCM_SUBSTREAM_PRIVATE_DATA,snd_pcm_substream,private_data);
OFF(SND_PCM_SUBSTREAM_STREAM,snd_pcm_substream,stream);
OFF(SND_PCM_SUBSTREAM_RUNTIME,snd_pcm_substream,runtime);
OFF(SND_PCM_SUBSTREAM_NEXT,snd_pcm_substream,next);
SIZE(SND_PCM_RUNTIME_SIZE,snd_pcm_runtime);
OFF(SND_PCM_RUNTIME_HW,snd_pcm_runtime,hw);
OFF(SND_PCM_RUNTIME_CONTROL,snd_pcm_runtime,control);
OFF(SND_PCM_RUNTIME_STATUS,snd_pcm_runtime,status);
OFF(SND_PCM_RUNTIME_FORMAT,snd_pcm_runtime,format);
OFF(SND_PCM_RUNTIME_RATE,snd_pcm_runtime,rate);
OFF(SND_PCM_RUNTIME_CHANNELS,snd_pcm_runtime,channels);
OFF(SND_PCM_RUNTIME_BUFFER_SIZE,snd_pcm_runtime,buffer_size);
OFF(SND_PCM_RUNTIME_PERIOD_SIZE,snd_pcm_runtime,period_size);
OFF(SND_PCM_RUNTIME_DMA_AREA,snd_pcm_runtime,dma_area);
OFF(SND_PCM_RUNTIME_DMA_ADDR,snd_pcm_runtime,dma_addr);
OFF(SND_PCM_RUNTIME_DMA_BYTES,snd_pcm_runtime,dma_bytes);
OFF(SND_PCM_RUNTIME_FRAME_BITS,snd_pcm_runtime,frame_bits);
OFF(SND_PCM_RUNTIME_SAMPLE_BITS,snd_pcm_runtime,sample_bits);
SIZE(SND_PCM_HARDWARE_SIZE,snd_pcm_hardware);
OFF(SND_PCM_HARDWARE_INFO,snd_pcm_hardware,info);
OFF(SND_PCM_HARDWARE_FORMATS,snd_pcm_hardware,formats);
OFF(SND_PCM_HARDWARE_SUBFORMATS,snd_pcm_hardware,subformats);
OFF(SND_PCM_HARDWARE_RATES,snd_pcm_hardware,rates);
OFF(SND_PCM_HARDWARE_RATE_MIN,snd_pcm_hardware,rate_min);
OFF(SND_PCM_HARDWARE_RATE_MAX,snd_pcm_hardware,rate_max);
OFF(SND_PCM_HARDWARE_CHANNELS_MIN,snd_pcm_hardware,channels_min);
OFF(SND_PCM_HARDWARE_CHANNELS_MAX,snd_pcm_hardware,channels_max);
OFF(SND_PCM_HARDWARE_BUFFER_BYTES_MAX,snd_pcm_hardware,buffer_bytes_max);
OFF(SND_PCM_HARDWARE_PERIOD_BYTES_MIN,snd_pcm_hardware,period_bytes_min);
OFF(SND_PCM_HARDWARE_PERIOD_BYTES_MAX,snd_pcm_hardware,period_bytes_max);
OFF(SND_PCM_HARDWARE_PERIODS_MIN,snd_pcm_hardware,periods_min);
OFF(SND_PCM_HARDWARE_PERIODS_MAX,snd_pcm_hardware,periods_max);
OFF(SND_PCM_HARDWARE_FIFO_SIZE,snd_pcm_hardware,fifo_size);
SIZE(MUTEX_SIZE,mutex);
OFF(MUTEX_OWNER,mutex,owner);
OFF(MUTEX_WAIT_LIST,mutex,wait_list);
SIZE(COMPLETION_SIZE,completion);
OFF(COMPLETION_DONE,completion,done);
OFF(COMPLETION_WAIT,completion,wait);
SIZE(SWAIT_SIZE,swait_queue_head);
OFF(SWAIT_LIST,swait_queue_head,task_list);
SIZE(RAW_SPINLOCK_SIZE,raw_spinlock);
_Static_assert(HZ == LDRV_ABI_HZ, "HZ");
SIZE(TIMER_SIZE,timer_list);
OFF(TIMER_ENTRY,timer_list,entry);
OFF(TIMER_EXPIRES,timer_list,expires);
OFF(TIMER_FN,timer_list,function);
OFF(TIMER_FLAGS,timer_list,flags);
_Static_assert(sizeof(jiffies) == sizeof(unsigned long), "jiffies");
SIZE(WORK_SIZE,work_struct);
OFF(WORK_DATA,work_struct,data);
OFF(WORK_LIST,work_struct,entry);
OFF(WORK_FN,work_struct,func);
_Static_assert(WORK_STRUCT_NO_POOL == LDRV_ABI_WORK_INITIAL_DATA, "work initial data");
_Static_assert(WORK_CPU_UNBOUND == LDRV_ABI_WORK_CPU_UNBOUND, "work cpu");
_Static_assert(WORK_STRUCT_STATIC == 0, "work static profile");
_Static_assert(WQ_UNBOUND == LDRV_ABI_WQ_UNBOUND && __WQ_ORDERED == LDRV_ABI_WQ_ORDERED, "work flags");
_Static_assert(WQ_HIGHPRI == LDRV_ABI_WQ_HIGHPRI && WQ_MEM_RECLAIM == LDRV_ABI_WQ_MEM_RECLAIM, "work flags");

SIZE(SRCU_SIZE,srcu_struct);
_Static_assert(__builtin_types_compatible_p(typeof(&init_srcu_struct),int (*)(struct srcu_struct *)), "SRCU init ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__srcu_read_lock),int (*)(struct srcu_struct *)), "SRCU read ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__srcu_read_unlock),void (*)(struct srcu_struct *,int)), "SRCU unlock ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&synchronize_srcu),void (*)(struct srcu_struct *)), "SRCU synchronize ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&cleanup_srcu_struct),void (*)(struct srcu_struct *)), "SRCU cleanup ABI");

SIZE(HRTIMER_SIZE,hrtimer);
OFF(HRTIMER_EXPIRES,hrtimer,node.expires);
OFF(HRTIMER_SOFT,hrtimer,_softexpires);
OFF(HRTIMER_FN,hrtimer,function);
OFF(HRTIMER_BASE,hrtimer,base);
OFF(HRTIMER_STATE,hrtimer,state);
_Static_assert(CLOCK_MONOTONIC==1 && HRTIMER_MODE_ABS==0 && HRTIMER_MODE_REL==1, "hrtimer profile");
_Static_assert(HRTIMER_NORESTART==0 && HRTIMER_RESTART==1, "hrtimer restart ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&hrtimer_init),void (*)(struct hrtimer *,clockid_t,enum hrtimer_mode)), "hrtimer init ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&hrtimer_start_range_ns),void (*)(struct hrtimer *,ktime_t,u64,const enum hrtimer_mode)), "hrtimer start ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&hrtimer_cancel),int (*)(struct hrtimer *)), "hrtimer cancel ABI");

_Static_assert(sizeof(dev_t)==4 && MINORBITS==20 && CHRDEV_MAJOR_DYN_END==234 && CHRDEV_MAJOR_DYN_EXT_START==511 && CHRDEV_MAJOR_DYN_EXT_END==384, "character number profile");
_Static_assert(sizeof(struct class)==LDRV_ABI_CLASS_SIZE && __builtin_offsetof(struct class,name)==LDRV_ABI_CLASS_NAME,"class image profile");
_Static_assert(__builtin_types_compatible_p(typeof(&class_create),struct class *(*)(const char *)),"class create ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&class_destroy),void (*)(const struct class *)),"class destroy ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&alloc_chrdev_region),int (*)(dev_t *,unsigned,unsigned,const char *)),"character region allocation ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&unregister_chrdev_region),void (*)(dev_t,unsigned)),"character region unregister ABI");

_Static_assert(sizeof(struct device)==LDRV_ABI_DEVICE_SIZE,"device image size");
_Static_assert(__builtin_offsetof(struct device,kobj.name)==LDRV_ABI_DEVICE_KOBJECT_NAME && __builtin_offsetof(struct device,parent)==LDRV_ABI_DEVICE_PARENT && __builtin_offsetof(struct device,init_name)==LDRV_ABI_DEVICE_INIT_NAME,"device names and parent");
_Static_assert(__builtin_offsetof(struct device,devt)==LDRV_ABI_DEVICE_DEVT && __builtin_offsetof(struct device,class)==LDRV_ABI_DEVICE_CLASS && __builtin_offsetof(struct device,driver_data)==LDRV_ABI_DEVICE_DRIVER_DATA,"device class/number/data");
_Static_assert(__builtin_types_compatible_p(typeof(&device_create),struct device *(*)(const struct class *,struct device *,dev_t,void *,const char *,...)),"device create ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&device_destroy),void (*)(const struct class *,dev_t)),"device destroy ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&get_device),struct device *(*)(struct device *)),"get device ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&put_device),void (*)(struct device *)),"put device ABI");
_Static_assert(__builtin_offsetof(struct pci_driver,driver.pm)==LDRV_ABI_PCI_DRIVER_PM && __builtin_offsetof(struct pci_driver,suspend)==LDRV_ABI_PCI_DRIVER_LEGACY_SUSPEND && __builtin_offsetof(struct pci_driver,resume)==LDRV_ABI_PCI_DRIVER_LEGACY_RESUME,"PCI PM descriptor");
_Static_assert(sizeof(struct dev_pm_ops)==LDRV_ABI_DEV_PM_OPS_SIZE && __builtin_offsetof(struct dev_pm_ops,prepare)==LDRV_ABI_DEV_PM_PREPARE && __builtin_offsetof(struct dev_pm_ops,complete)==LDRV_ABI_DEV_PM_COMPLETE && __builtin_offsetof(struct dev_pm_ops,suspend)==LDRV_ABI_DEV_PM_SUSPEND && __builtin_offsetof(struct dev_pm_ops,resume)==LDRV_ABI_DEV_PM_RESUME,"PCI PM callbacks");
_Static_assert(__builtin_types_compatible_p(typeof(((struct dev_pm_ops *)0)->prepare),int (*)(struct device *)) && __builtin_types_compatible_p(typeof(((struct dev_pm_ops *)0)->complete),void (*)(struct device *)) && __builtin_types_compatible_p(typeof(((struct dev_pm_ops *)0)->suspend),int (*)(struct device *)) && __builtin_types_compatible_p(typeof(((struct dev_pm_ops *)0)->resume),int (*)(struct device *)),"PM callback ABI");

_Static_assert(DL_FLAG_STATELESS==1 && DL_FLAG_AUTOREMOVE_CONSUMER==2 && DL_FLAG_PM_RUNTIME==4,"device link flags ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&device_link_add),struct device_link *(*)(struct device *,struct device *,u32)),"device link add ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&device_link_del),void (*)(struct device_link *)),"device link del ABI");

_Static_assert(__builtin_types_compatible_p(typeof(&disable_irq),void (*)(unsigned int)),"disable IRQ ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&enable_irq),void (*)(unsigned int)),"enable IRQ ABI");

_Static_assert(__builtin_types_compatible_p(typeof(&pci_iomap_wc),void *(*)(struct pci_dev *,int,unsigned long)),"PCI WC iomap ABI");

_Static_assert(IORESOURCE_MEM==0x200 && IORESOURCE_PREFETCH==0x2000 && IORESOURCE_MEM_64==0x100000,"PCI native resource flags ABI");

/* Failure/diagnostic entry points are functions, not success-return stubs. */
_Static_assert(__builtin_types_compatible_p(typeof(&BUG_func), void (*)(void)), "BUG_func ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__fortify_panic), void (*)(u8,size_t,size_t)), "__fortify_panic ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dump_stack), void (*)(void)), "dump_stack ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__warn_printk), void (*)(const char *,...)), "__warn_printk ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&_dev_err), void (*)(const struct device *,const char *,...)), "_dev_err ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&_dev_warn), void (*)(const struct device *,const char *,...)), "_dev_warn ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&_dev_notice), void (*)(const struct device *,const char *,...)), "_dev_notice ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&_dev_info), void (*)(const struct device *,const char *,...)), "_dev_info ABI");

SIZE(RATELIMIT_SIZE,ratelimit_state);
_Static_assert(__builtin_offsetof(struct ratelimit_state,lock)==0,"ratelimit raw lock ABI");
OFF(RATELIMIT_INTERVAL,ratelimit_state,interval);
OFF(RATELIMIT_BURST,ratelimit_state,burst);
OFF(RATELIMIT_PRINTED,ratelimit_state,printed);
OFF(RATELIMIT_MISSED,ratelimit_state,missed);
OFF(RATELIMIT_FLAGS,ratelimit_state,flags);
OFF(RATELIMIT_BEGIN,ratelimit_state,begin);
_Static_assert(__builtin_types_compatible_p(typeof(&___ratelimit), int (*)(struct ratelimit_state *,const char *)), "ratelimit ABI");

SIZE(DRIVER_SIZE,device_driver);
SIZE(BUS_SIZE,bus_type);
SIZE(DDEBUG_SIZE,_ddebug);
OFF(DEVICE_DRIVER,device,driver);
OFF(DEVICE_BUS,device,bus);
OFF(DRIVER_NAME,device_driver,name);
OFF(PCI_DRIVER_DRIVER,pci_driver,driver);
OFF(BUS_NAME,bus_type,name);
OFF(DDEBUG_MODNAME,_ddebug,modname);
OFF(DDEBUG_FUNCTION,_ddebug,function);
OFF(DDEBUG_FILENAME,_ddebug,filename);
_Static_assert(__builtin_types_compatible_p(typeof(&dev_driver_string),const char *(*)(const struct device *)),"dev_driver_string ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__dynamic_pr_debug),void (*)(struct _ddebug *,const char *,...)),"__dynamic_pr_debug ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&__dynamic_dev_dbg),void (*)(struct _ddebug *,const struct device *,const char *,...)),"__dynamic_dev_dbg ABI");
_Static_assert(_DPRINTK_FLAGS_PRINT==1 && _DPRINTK_FLAGS_INCL_MODNAME==2 && _DPRINTK_FLAGS_INCL_FUNCNAME==4 && _DPRINTK_FLAGS_INCL_LINENO==8 && _DPRINTK_FLAGS_INCL_TID==16 && _DPRINTK_FLAGS_INCL_SOURCENAME==32,"dynamic debug flags");

_Static_assert(__builtin_types_compatible_p(typeof(&__check_object_size),void (*)(const void *,unsigned long,bool)),"object size ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&_copy_to_user),unsigned long (*)(void *,const void *,unsigned long)),"copy to user ABI");

_Static_assert(__builtin_types_compatible_p(typeof(&memcpy),void *(*)(void *,const void *,size_t)),"memcpy ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&memset),void *(*)(void *,int,size_t)),"memset ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&strcmp),int (*)(const char *,const char *)),"strcmp ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&strncpy),char *(*)(char *,const char *,size_t)),"strncpy ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&snprintf),int (*)(char *,size_t,const char *,...)),"snprintf ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&ktime_get),ktime_t (*)(void)),"ktime_get ABI");

_Static_assert(__builtin_types_compatible_p(typeof(&usleep_range_state),void (*)(unsigned long,unsigned long,unsigned int)),"usleep_range_state ABI");
_Static_assert(TASK_UNINTERRUPTIBLE==2,"uninterruptible task state");

/* Canonical virtual Linux PAT representation; native VM attributes differ. */
_Static_assert(sizeof(pgprot_t)==8 && _Alignof(pgprot_t)==8 && __builtin_offsetof(pgprot_t,pgprot)==0, "x86 single INTEGER-register pgprot ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&cachemode2protval), unsigned long (*)(enum page_cache_mode)), "cachemode function ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&pgprot_writecombine), pgprot_t (*)(pgprot_t)), "writecombine function ABI");
_Static_assert(_PAGE_CACHE_MODE_WB==0 && _PAGE_CACHE_MODE_WC==1 && _PAGE_CACHE_MODE_UC_MINUS==2 && _PAGE_CACHE_MODE_UC==3 && _PAGE_CACHE_MODE_WT==4 && _PAGE_CACHE_MODE_WP==5 && _PAGE_CACHE_MODE_NUM==8, "x86 cache mode enum");
_Static_assert(_PAGE_PWT==8 && _PAGE_PCD==16 && _PAGE_PAT==128 && _PAGE_PAT_LARGE==4096, "x86 cache protection bits");

_Static_assert(sizeof(struct paravirt_patch_template)==664 && _Alignof(struct paravirt_patch_template)==8, "paravirt template size/alignment");
_Static_assert(__builtin_offsetof(struct paravirt_patch_template,irq.save_fl)==240 && __builtin_offsetof(struct paravirt_patch_template,irq.irq_disable)==248 && __builtin_offsetof(struct paravirt_patch_template,irq.irq_enable)==256, "callee-save IRQ PV slots");
_Static_assert(sizeof(struct paravirt_callee_save)==8 && __builtin_offsetof(struct paravirt_callee_save,func)==0, "callee-save pointer wrapper");

_Static_assert(sizeof(struct cpuinfo_x86)==328 && _Alignof(struct cpuinfo_x86)==8 && __builtin_offsetof(struct cpuinfo_x86,x86)==1 && sizeof(((struct cpuinfo_x86 *)0)->x86)==1, "restricted boot CPU family field view");

/* The VMA is a private byte image, not a native vm_map_entry. */
_Static_assert(sizeof(struct vm_area_struct)==176 && _Alignof(struct vm_area_struct)==8, "VMA image size/alignment");
_Static_assert(__builtin_offsetof(struct vm_area_struct,vm_start)==0 && __builtin_offsetof(struct vm_area_struct,vm_end)==8 && __builtin_offsetof(struct vm_area_struct,vm_mm)==16 && __builtin_offsetof(struct vm_area_struct,vm_page_prot)==24 && __builtin_offsetof(struct vm_area_struct,vm_flags)==32 && __builtin_offsetof(struct vm_area_struct,vm_pgoff)==120, "VMA view offsets");
_Static_assert(__builtin_types_compatible_p(typeof(&vm_iomap_memory),int (*)(struct vm_area_struct *,phys_addr_t,unsigned long)), "I/O mapping ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&dma_mmap_attrs),int (*)(struct device *,struct vm_area_struct *,void *,dma_addr_t,size_t,unsigned long)), "six argument coherent mapping ABI");
_Static_assert(VM_READ==1 && VM_WRITE==2 && VM_EXEC==4 && VM_SHARED==8 && VM_MAYREAD==16 && VM_MAYWRITE==32 && VM_MAYEXEC==64 && VM_MAYSHARE==128 && (VM_IO|VM_PFNMAP|VM_DONTEXPAND|VM_DONTDUMP)==0x04044400, "VMA permission and mapping flags");
