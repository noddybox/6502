/*

    6502 - 6502 emulation

    Copyright (C) 2027  Ian Cowburn <deathstation9000@gmail.com>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, see <http://www.gnu.org/licenses/>

    -------------------------------------------------------------------------

    EMMA testbed

*/

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include <stdarg.h>

#include "6502.h"
#include "expr.h"


#define TRUE 1
#define FALSE 0

#define HI(w)	((w)&0xff)
#define LO(w)	(((w)&0xff00)>>8)
#define MK(h,l)	(((C6502Word)(h))<<8|(l))

/* ---------------------------------------- GLOBALS
*/
static C6502		*cpu;
C6502Byte		memory[0x10000];
static sig_atomic_t	stop=FALSE;
static int		quit=FALSE;

static int		quiet_run=TRUE;
static int		single_step=FALSE;
static int		mem_trace=FALSE;

static C6502Word	bottom=0;
static C6502Word	top=0xffff;

static C6502Val		int_raise=0;

static C6502Label	*label=NULL;

static FILE		*log=NULL;

static int		test_mode = FALSE;


/* ---------------------------------------- PROTOS
*/
static void		Log(const char *format, ...);
static void		Run(char *p);
static C6502Word	Address(const char *p);
static const char	*GetLabel(C6502 *cpu, C6502Word addr);
static const char	*Disassemble(C6502Word *addr);


/* ---------------------------------------- SIGNALS
*/
static void	SigInt(int sig)
{
    stop=TRUE;
    signal(SIGINT,SigInt);
}


/* ---------------------------------------- EXIT
*/
static void Exit(const char *message)
{
    fprintf(stderr, "%s\n", message);
    exit(EXIT_FAILURE);
}


/* ---------------------------------------- MEMORY
*/
static C6502Byte Peek(C6502 *cpu, C6502Word addr)
{
    if (mem_trace)
    {
    	Log("Read  %2.2x from %4.4x\n",memory[addr],addr);
    }

    return memory[addr];
}


static C6502Byte DisPeek(C6502 *cpu, C6502Word addr)
{
    return memory[addr];
}


static void Poke(C6502 *cpu, C6502Word addr, C6502Byte b)
{
    if (addr>=bottom && addr<=top)
    {
	if (mem_trace)
	{
	    Log("Wrote %2.2x to   %4.4x\n",b,addr);
	}

	memory[addr]=b;
    }
}


/* ---------------------------------------- COMMANDS AND ASSOC UTILS
*/
static void Log(const char *format, ...)
{
    static char buff[4096];

    va_list va;

    va_start(va,format);

    vsprintf(buff,format,va);

    printf("%s",buff);

    if (log)
    	fprintf(log,"%s",buff);

    va_end(va);
}


static void *Malloc(size_t len)
{
    void *n;

    n=malloc(len);

    if (!n)
    {
    	fprintf(stderr,"malloc failed\n");
	exit(EXIT_FAILURE);
    }

    return n;
}

static void *Realloc(void *p, size_t len)
{
    void *n;

    n=realloc(p,len);

    if (!n)
    {
    	fprintf(stderr,"realloc failed\n");
	exit(EXIT_FAILURE);
    }

    return n;
}

static char *StrCopy(const char *p)
{
    return strcpy(Malloc(strlen(p)+1),p);
}

static const int ToHex(char c)
{
    c=toupper(c);

    if (c>='0' && c<='9')
    	return c-'0';

    if (c>='A' && c<='F')
    	return c-'A'+10;

    return 0;
}

static const char *FlagString(C6502Byte flag)
{
    static char s[]="76543210";
    static char c[]="NO5BDIZC";
    int f;

    for(f=0;f<8;f++)
	if (flag&(1<<(7-f)))
	    s[f]=c[f];
	else
	    s[f]='-';

    return s;
}


static void DisplayState(void)
{
    C6502State state;

    C6502GetState(cpu, &state);

    Log("A=%2.2x  P=%s ", state.A, FlagString(state.P));
    Log("X=%2.2x  Y=%2.2x  S=%2.2x\n",state.X, state.Y, state.S);
    Log("%s\n",Disassemble(&state.PC));
}


static int StrEq(const char *a, const char *b)
{
    while(*a && *b && tolower(*a)==tolower(*b))
    {
    	a++;
	b++;
    }

    if (*a || *b)
	return FALSE;
    else
	return TRUE;
}


static int Expand(void *client, const char *p, long *res)
{
    C6502 *cpu = client;
    C6502State state;
    int ok=TRUE;

    C6502GetState(cpu, &state);

    if (StrEq(p,"PC"))
    	*res=state.PC;
    else if (StrEq(p,"A"))
    	*res=state.A;
    else if (StrEq(p,"X"))
    	*res=state.X;
    else if (StrEq(p,"Y"))
    	*res=state.Y;
    else if (StrEq(p,"S"))
    	*res=state.S;
    else if (StrEq(p,"P"))
    	*res=state.P;
    else if (StrEq(p,"SP"))
    	*res=state.S + 0x100;
    else if (StrEq(p,"SR"))
    	*res=state.P;
    else if (p[0]=='@')
    {
	C6502Word n;

	n=Address(p+1);
	*res=MK(memory[n+1],memory[n]);

    }
    else if (p[0]=='#')
    {
	C6502Word n;

	n=Address(p+1);
	*res=memory[n];
    }
    else        /* Check for labels */
    {
        int f;

        ok=FALSE;

        for(f=0;label && label[f].label;f++)
        {
            if (StrEq(p,label[f].label))
            {
                *res=label[f].address;
                ok=TRUE;
                break;
            }
        }
    }

    return ok;
}


static C6502Word Address(const char *p)
{
    long e=0;

    if (!ExprEval(p,&e,Expand,cpu))
	Log("%s\n",ExprError());

    return (C6502Word)e;
}


static const char *Disassemble(C6502Word *addr)
{
    return C6502Disassemble(cpu,addr);
}


static C6502Val Val(const char *p)
{
    long e=0;

    if (!ExprEval(p,&e,Expand,cpu))
	Log("%s\n",ExprError());

    return (C6502Val)e;
}


static void DoHelp(int no, const char *arg[])
{
    Log("?/help         - help\n");
    Log("RETURN         - Repeat last command if was d, x or n\n");
    Log("!cmd           - run shell cmd\n");
    Log(". file         - run commands from file\n");
    Log("> [file]       - Set logging file (no argument to close)\n");
    Log("l file addr    - load file at address\n");
    Log("i file         - load intel HEX format file\n");
    Log("d [addr [len]] - disassemble from addr for len bytes\n");
    Log("x [addr [len]] - dump from addr for len bytes\n");
    Log("D [file]       - show/set disassembly labels\n");
    Log("p [addr]       - Set PC to addr [pop PC from stack]\n");
    Log("s              - Single step from current PC\n");
    Log("n              - Step over current instruction (ie. don't step into JSR)\n");
    Log("r [addr]       - Run from addr [current PC]\n");
    Log("u expr [addr]  - Run from addr [current PC] until expr is !0\n");
    Log("z              - Show C6502 state\n");
    Log("q              - Toggle silent running\n");
    Log("S              - Toggle single step\n");
    Log("w bottom top   - Set range of writable memory\n");
    Log("I T-state      - Raise an interrupt every T-state\n");
    Log("N              - Raise an NMI\n");
    Log("T              - Toggle memory tracing\n");
    Log("R              - Toggle test mode for running tests from test.dat\n");
    Log("^D/quit        - quit\n");
}


static void DoScript(int no, const char *arg[])
{
    FILE *fp;
    char buff[1024];

    if (no<2)
    {
    	Log("Missing arguments\n");
	return;
    }

    if (!(fp=fopen(arg[1],"r")))
    {
    	Log("Failed to open %s\n",arg[1]);
	return;
    }

    while(fgets(buff,sizeof buff,fp))
    {
	Log("EMMA> %s",buff);

	if (buff[0] && buff[0]!='\n')
	    Run(buff);
    }

    fclose(fp);
}


static void DoLog(int no, const char *arg[])
{
    if (no<2)
    {
	if (log)
	    fclose(log);

	log=NULL;
	return;
    }

    if (!(log=fopen(arg[1],"w")))
    {
    	Log("Failed to open %s\n",arg[1]);
	return;
    }
    else
    	setbuf(log,NULL);
}


static void DoLoad(int no, const char *arg[])
{
    FILE *fp;
    C6502Word addr;
    int c;
    int total;

    if (no<3)
    {
    	Log("Missing arguments\n");
	return;
    }

    addr=Address(arg[2]);

    if (!(fp=fopen(arg[1],"rb")))
    {
    	Log("Failed to open %s\n",arg[1]);
	return;
    }

    total=0;

    while((c=getc(fp))!=EOF)
    {
    	memory[addr++]=(C6502Byte)c;
	total++;
    }

    Log("Read 0x%4.4x bytes from %s\n",total,arg[1]);

    fclose(fp);
}


static void DoIntel(int no, const char *arg[])
{
    FILE *fp;
    char buff[1024];
    int done=FALSE;

    if (no<2)
    {
    	Log("Missing arguments\n");
	return;
    }

    if (!(fp=fopen(arg[1],"r")))
    {
    	Log("Failed to open %s\n",arg[1]);
	return;
    }

    while(!done)
    {
    	if (!fgets(buff,sizeof buff,fp))
	{
	    Log("Missing EOF record\n");
	    done=TRUE;
	}

	if (!done && buff[0]!=':')
	{
	    Log("Invalid Intel HEX file\n");
	    done=TRUE;
	}

	if (!done && buff[8]=='1')
	{
	    Log("<EOF>\n");
	    done=TRUE;
	}

	if (!done)
	{
	    C6502Word addr;
	    int len;
	    int f;

	    len=ToHex(buff[1])<<4|ToHex(buff[2]);

	    addr=ToHex(buff[3])<<12|ToHex(buff[4])<<8|
		 ToHex(buff[5])<<4|ToHex(buff[6]);

	    Log("Segment of 0x%2.2x bytes at address 0x%4.4x\n",len,addr);

	    for(f=0;f<len;f++)
	    {
	    	C6502Byte b;

		b=ToHex(buff[f*2+9])<<4|ToHex(buff[f*2+10]);
		memory[addr++]=b;
	    }
	}
    }

    fclose(fp);
}


static void DoDis(int no, const char *arg[])
{
    static C6502Word last=0;
    C6502Word addr;
    C6502Word len;
    C6502Word prev;

    if (no<2)
    	addr=last;
    else
	addr=Address(arg[1]);

    if (no<3)
	len=32;
    else
	len=Address(arg[2]);

    prev=len;

    while(len<=prev)
    {
    	C6502Word orig=addr;
	const char *l;

	if ((l=GetLabel(cpu,orig)))
	    Log("*** %s ***\n",l);

	Log("%s\n",Disassemble(&addr));
	prev=len;
	len-=(addr-orig);
    }

    last=addr;
}


static void DoDump(int no, const char *arg[])
{
    static C6502Word last=0;
    C6502Word addr;
    C6502Word len;
    int count=0;
    char asc[9];

    if (no<2)
	addr=last;
    else
	addr=Address(arg[1]);

    if (no<3)
	len=32;
    else
	len=Address(arg[2]);

    while(len>0)
    {
	if ((count%8)==0)
	    Log("0x%4.4x: ",addr);

	Log("  0x%2.2x",memory[addr]);

	if (isprint(memory[addr]))
	    asc[count%8]=memory[addr];
	else
	    asc[count%8]='.';

	asc[(count%8)+1]=0;

	addr++;
	count++;

	if ((count%8)==0)
	    Log("  %s\n",asc);

	len--;
    }

    if (count%8)
    {
	while(count%8)
	{
	    Log("      ");
	    count++;
	}

	Log("  %s\n",asc);
    }

    last=addr;
}


static void DoLabel(int no, const char *arg[])
{
    FILE *fp;
    char buff[1024];
    int f;

    if (no<2)
    {
	for(f=0;label && label[f].label;f++)
	    printf("%-20.20s = %8.8x\n",label[f].label,label[f].address);

	return;
    }

    if (!(fp=fopen(arg[1],"r")))
    {
    	Log("Failed to open %s\n",arg[1]);
	return;
    }

    if (label)
    {
	for(f=0;label && label[f].label;f++)
	    free((void *)label[f].label);

	free(label);
    }

    label=NULL;
    f=0;

    while(fgets(buff,sizeof buff,fp))
    {
    	char *name=NULL;
	char *addr=NULL;

	if (strlen(buff) && buff[strlen(buff)-1]=='\n')
	    buff[strlen(buff)-1]=0;

	name=strtok(buff," \t");

	if (name)
	    addr=strtok(NULL," \t");

	if (name && addr)
	{
	    label=Realloc(label,sizeof(*label)*(f+2));

	    label[f].label=StrCopy(name);
	    label[f].address=Address(addr);

	    f++;
	}
    }

    if (label)
    	label[f].label=NULL;

    C6502SetLabels(cpu, label);

    fclose(fp);
}


static void DoStep(int no, const char *arg[])
{
    DisplayState();
    C6502SingleStep(cpu);
    stop=FALSE;
}


static void DoStepOver(int no, const char *arg[])
{
    C6502Word next;

    next = C6502PC(cpu);

    C6502Disassemble(cpu, &next);

    while (!stop && C6502PC(cpu) != next)
    {
    	C6502SingleStep(cpu);
    }

    DisplayState();
    stop=FALSE;
}


static void DoSetPC(int no, const char *arg[])
{
    if (no<2)
    {
	C6502State state;

	C6502GetState(cpu, &state);

    	state.PC=MK(memory[0x100 + state.S],memory[0x100 + state.S - 1]);
	state.S-=2;

	C6502SetState(cpu, &state);

	DisplayState();
    }
    else
	C6502SetPC(cpu, Address(arg[1]));
}


static void DoRun(int no, const char *arg[])
{
    if (no>1)
    {
	C6502SetPC(cpu, Address(arg[1]));
    }

    while(!stop)
    {
	if (!quiet_run)
	    DisplayState();

	C6502SingleStep(cpu);

	if (single_step)
	{
	    Log("<step>");
	    fflush(stdout);
	    getchar();
	}
    }

    stop=FALSE;
}


static void DoUntil(int no, const char *arg[])
{
    if (no<2)
    {
    	Log("Missing arguments\n");
	return;
    }

    if (no>2)
    {
	C6502SetPC(cpu, Address(arg[2]));
    }

    while(!stop)
    {
	long e;

	if (!ExprEval(arg[1],&e,Expand,cpu))
	    Log("%s\n",ExprError());

	if (e)
	{
	    Log("%s TRUE\n",arg[1]);
	    stop=TRUE;
	}
	else
	{
	    if (!quiet_run)
		DisplayState();

	    C6502SingleStep(cpu);
	}
    }

    stop=FALSE;
}


static void DoShow(int no, const char *arg[])
{
    DisplayState();
}


static void DoSilent(int no, const char *arg[])
{
    quiet_run=!quiet_run;

    if (quiet_run)
    	Log("Quiet running set\n");
    else
    	Log("Noisy running set\n");
}


static void DoRange(int no, const char *arg[])
{
    if (no<3)
    {
    	Log("Missing arguments\n");
	return;
    }

    bottom=(Address(arg[1]))/256;
    top=Address(arg[2])/256;

    Log("Writable memory between 0x%4.4x and 0x%4.4x\n",bottom*256,top*256);
}


static void DoSingle(int no, const char *arg[])
{
    single_step=!single_step;

    if (single_step)
    	Log("Single step running set\n");
    else
    	Log("Continuous running set\n");
}


static void DoIntRaise(int no, const char *arg[])
{
    if (no<1)
    {
    	Log("Missing arguments\n");
	return;
    }

    int_raise=Val(arg[1]);

    if (int_raise)
    	Log("Interrupt every %lu T-states\n",int_raise);
    else
    	Log("Interrupt disabled\n");
}


static void DoNMIRaise(int no, const char *arg[])
{
    C6502NMI(cpu);
}


static void DoMemTrace(int no, const char *arg[])
{
    mem_trace=!mem_trace;

    if (mem_trace)
    	Log("Memory tracing on\n");
    else
    	Log("Memory tracing off\n");
}


static void DoTestMode(int no, const char *arg[])
{
    test_mode = !test_mode;
    Log("test.dat callback mode: %s\n", test_mode ? "ON":"OFF");
}


static void DoQuit(int no, const char *arg[])
{
    quit=TRUE;
}


static void Run(char *cmd)
{
    static char last_cmd[1024]={0};
    static const struct
    {
	const char	*cmd;
	const int	store;
	void		(*handler)(int no, const char *arg[]);
    } cmd_table[]=
	    {
		{"?",	FALSE,	DoHelp},
		{"help",FALSE,	DoHelp},
		{".",	FALSE,	DoScript},
		{">",	FALSE,	DoLog},
		{"l",	FALSE,	DoLoad},
		{"i",	FALSE,	DoIntel},
		{"d",	TRUE,	DoDis},
		{"x",	TRUE,	DoDump},
		{"D",	FALSE,	DoLabel},
		{"p",	FALSE,	DoSetPC},
		{"n",	TRUE,	DoStepOver},
		{"r",	FALSE,	DoRun},
		{"u",	FALSE,	DoUntil},
		{"z",	FALSE,	DoShow},
		{"s",	TRUE,	DoStep},
		{"S",	FALSE,	DoSingle},
		{"w",	FALSE,	DoRange},
		{"I",	FALSE,	DoIntRaise},
		{"N",	FALSE,	DoNMIRaise},
		{"T",	FALSE,	DoMemTrace},
		{"R",	FALSE,  DoTestMode},
		{"q",	FALSE,  DoSilent},
		{"quit",FALSE,  DoQuit},
		{NULL,	FALSE,	NULL}
	    };

    char buff[1024];
    const char *arg[4];
    int use_last=FALSE;
    int no;

    if (cmd[0] && cmd[0]!='\n')
    {
	strcpy(buff,cmd);
    }
    else
    {
    	strcpy(buff,last_cmd);
	use_last=TRUE;
    }

    if (buff[0]=='#')
    	return;

    if (buff[0]=='!')
	system(buff+1);
    else
    {
	no=0;

	arg[0]=strtok(buff," \t\n");

	while(no<3 && arg[no])
	    arg[++no]=strtok(NULL," \t\n");

	if (arg[0])
	{
	    int f;
	    int done=FALSE;

	    for(f=0;!done && cmd_table[f].cmd;f++)
		if (strcmp(cmd_table[f].cmd, arg[0]) == 0)
		{
		    if (cmd_table[f].store)
		    {
			if (!use_last)
			    strcpy(last_cmd,cmd);
		    }
		    else
		    	last_cmd[0]=0;

		    done=TRUE;
		    cmd_table[f].handler(no,arg);
		}

	    if (!done)
		Log("Syntax error\n");
	}
    }
}


/* ---------------------------------------- MEMORY
*/
static const char *GetLabel(C6502 *cpu, C6502Word addr)
{
    int f;

    for(f=0;label && label[f].label;f++)
    	if (label[f].address==addr)
	    return label[f].label;

    return NULL;
}


static int Jam(C6502 *cpu, C6502Val v)
{
    Log("Processor jammed\n");
    stop=TRUE;
    return TRUE;
}


static int IntCheck(C6502 *cpu, C6502Val v)
{
    if (int_raise && v>int_raise)
    {
	Log("Interrupt raised\n");
    	C6502Interrupt(cpu);
	C6502ResetCycles(cpu,v-int_raise);
    }

    if (test_mode)
    {
	static char test[256];
	static int failed = FALSE;
	C6502State state;

	C6502GetState(cpu, &state);

    	if (state.PC == 0x200b)
	{
	    C6502Word addr = MK(state.Y, state.X);
	    int i = 0;

	    while(test[i++] = memory[addr++]);
	}
    	else if (state.PC == 0x2013)
	{
	    Log("%s - FAILED\n", test);
	    failed = TRUE;
	}
    	else if (state.PC == 0x201b)
	{
	    Log("%s - PASSED\n", test);
	}
	else if (state.PC == 0x2023)
	{
	    if (failed)
	    {
		Log("Stopping on first failure\n");
		stop = TRUE;
		failed = FALSE;
	    }
	}
	else if (state.PC == 0x202b)
	{
	    Log("Tests finished\n");
	    stop = TRUE;
	}
    	else if (state.PC == 0x2033)
	{
	    Log("%c", state.A);
	}

	C6502SetState(cpu, &state);
    }

    return TRUE;
}


/* ---------------------------------------- MAIN
*/
int main(int argc, char *argv[])
{
    const char *autoarg[2]={".","auto"};

    cpu=C6502Init(Peek, Poke, DisPeek, Exit);

    if (!cpu)
    {
    	printf("Failed to initialise C6502\n");
	return EXIT_FAILURE;
    }

    C6502LodgeCallback(cpu,e6502_JAM,Jam);
    C6502LodgeCallback(cpu,e6502_Instruction,IntCheck);

    signal(SIGINT,SigInt);

    if (argc>1)
    {
	if (strcmp(argv[1],"-a")!=0)
	{
	    autoarg[1]=argv[1];
	    DoScript(2,autoarg);
	}
    }
    else
	DoScript(2,autoarg);

    while(!quit)
    {
	char buff[1024];

    	Log("EMMA> ");
	fflush(stdout);

	if (!fgets(buff,sizeof buff,stdin))
	{
	    quit=TRUE;
	    continue;
	}

	Run(buff);
    }

    if (log)
    {
    	fclose(log);
    }

    return EXIT_SUCCESS;
}
