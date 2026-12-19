import type { ValdiOctaneElement } from './Intrinsics/jsx-runtime';

export type ValdiComponent<Props = object> = (props: Props) => ValdiOctaneElement;
export type ValdiChild = ValdiOctaneElement | string | number | boolean | null | undefined | readonly ValdiChild[];
