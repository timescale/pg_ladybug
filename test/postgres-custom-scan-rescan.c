/* Tests for postgres-custom-scan-rescan */

typedef struct Bitmapset Bitmapset;
typedef struct List List;

typedef struct PlanState
{
	Bitmapset *chgParam;
} PlanState;

typedef struct CustomScanState
{
	PlanState ps;
	List *custom_ps;
} CustomScanState;

typedef struct CustomExecMethods
{
	const char *CustomName;
	void (*BeginCustomScan)(CustomScanState *node);
	void (*EndCustomScan)(CustomScanState *node);
	void (*ReScanCustomScan)(CustomScanState *node);
} CustomExecMethods;

extern void ExecReScan(PlanState *node);
extern void ExecEndNode(PlanState *node);
extern void UpdateChangedParamSet(PlanState *node, Bitmapset *newchg);
extern PlanState *first_child(List *list);

static void
end_child(CustomScanState *node)
{
	ExecEndNode(first_child(node->custom_ps));
}

static void
rescan_wrong(CustomScanState *node)
{
	ExecReScan(first_child(node->custom_ps)); /* expect: postgres-custom-scan-rescan */
}

static void
rescan_wrong_twice(CustomScanState *node)
{
	if (node->custom_ps)
		ExecReScan(first_child(node->custom_ps)); /* expect: postgres-custom-scan-rescan */
	ExecReScan(first_child(node->custom_ps));
}

static void
rescan_wrong_assigned(CustomScanState *node)
{
	ExecReScan(first_child(node->custom_ps)); /* expect: postgres-custom-scan-rescan */
}

static void
rescan_wrong_positional(CustomScanState *node)
{
	ExecReScan(first_child(node->custom_ps)); /* expect: postgres-custom-scan-rescan */
}

static void
rescan_forwards(CustomScanState *node)
{
	PlanState *child = first_child(node->custom_ps);

	if (node->ps.chgParam != 0)
		UpdateChangedParamSet(child, node->ps.chgParam);
	ExecReScan(child);
}

static void
rescan_no_child(CustomScanState *node)
{
	node->ps.chgParam = 0;
}

/* Not a rescan function of a custom scan */
void
rescan_other(PlanState *node)
{
	ExecReScan(node);
}

static CustomExecMethods wrong_methods = {
	.CustomName = "wrong",
	.EndCustomScan = end_child,
	.ReScanCustomScan = rescan_wrong,
};

static const CustomExecMethods wrong_twice_methods = {
	.ReScanCustomScan = rescan_wrong_twice,
};

static CustomExecMethods wrong_positional_methods = { "positional",
													  0,
													  end_child,
													  rescan_wrong_positional };

static CustomExecMethods forwards_methods = {
	.CustomName = "forwards",
	.ReScanCustomScan = rescan_forwards,
};

static CustomExecMethods no_child_methods = {
	.ReScanCustomScan = rescan_no_child,
};

static CustomExecMethods no_rescan_methods = {
	.CustomName = "no rescan",
	.EndCustomScan = end_child,
};

static CustomExecMethods assigned_methods;

void
init_methods(void)
{
	assigned_methods.ReScanCustomScan = rescan_wrong_assigned;
	(void) wrong_methods;
	(void) wrong_twice_methods;
	(void) wrong_positional_methods;
	(void) forwards_methods;
	(void) no_child_methods;
	(void) no_rescan_methods;
}
